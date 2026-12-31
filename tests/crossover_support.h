/// @file crossover_support.h
/// @brief What the crossover's batteries share: shapes and layouts of corners, makers of both
/// forms, a stage held with its state, comparisons bit for bit, the response a crossover has in
/// exact arithmetic, the tree worked by hand, a ramp worked frame by frame, a pin's run, a tone's gain
/// by least squares, and the loudest input a crossover is given.
//
// Copyright 2026 Timothy Place
//
// The closed form is worked from the definitions and from nothing of the library's but a design's
// `g`: the tree's shape, the Butterworth's `k` and the bilinear transform. It is in long double,
// which is double on MSVC and on the Arm targets, so what is held against it is held to a double's
// digits.

#ifndef CATENAE_TESTS_CROSSOVER_SUPPORT_H
#define CATENAE_TESTS_CROSSOVER_SUPPORT_H

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <type_traits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/compiler.h"
#include "catenae/crossover.h"
#include "catenae/detail/residue.h"
#include "catenae/stage.h"
#include "catenae_test/harness.h"

namespace crossover_support {

    using catenae::crossover;
    using catenae::crossover_design;
    using catenae::crossover_spec;
    using catenae::ramped_crossover_design;
    using catenae::redesign;
    using catenae::storage_t;

    // --- Where a test runs, and what it prints ---------------------------------------------------

#if defined(CATENAE_TEST_EMULATED)
    constexpr bool emulated = true; // on a Cortex-M under QEMU a sweep strides, and its test says so
#else
    constexpr bool emulated = false;
#endif

    /// `host` on a hosted target and `board` on a Cortex-M under QEMU: a sweep's length, or a count of
    /// frames.
    template <typename T>
    constexpr T sized(T host, T board) {
        return emulated ? board : host;
    }

    constexpr double      pi      = 3.14159265358979323846;
    constexpr long double pi_long = 3.141592653589793238462643383279502884L;
    constexpr double      rate    = 48000.0; ///< what a corner in hertz is of

    template <typename S>
    const char* name_of() {
        return std::is_same<S, float>::value ? "float" : (std::is_same<S, double>::value ? "double" : "q4_27");
    }

    inline const char* name_of(redesign form) {
        return form == redesign::ramps ? "ramps" : "steps";
    }

    inline double decibels(double ratio) {
        return 20.0 * std::log10(ratio);
    }

    /// A residue as a double, by its bits: a double stage's is float's smallest positive value, which a
    /// thread that flushes to zero reads as 0 in any arithmetic, a conversion included.
    inline double residue_of(float residue) {
        const std::uint32_t bits = catenae::detail::residue_bits(residue);
        if (((bits >> 23U) & 0xFFU) == 0) {
            return std::ldexp(static_cast<double>(bits & 0x7FFFFFU), -149);
        }
        return static_cast<double>(residue);
    }

    // --- A format's values -----------------------------------------------------------------------

    /// `x` as a sample of S: a cast, or in Q4.27 the integer nearest it, held to the format.
    template <typename S>
    storage_t<S> value_of(double x) {
        if constexpr (catenae::format_traits<S>::is_fixed_point) {
            const double raw = std::floor(x * 134217728.0 + 0.5);
            return static_cast<storage_t<S>>(std::min(std::max(raw, -2147483648.0), 2147483647.0));
        }
        else {
            return static_cast<S>(x);
        }
    }

    /// What a sample of S stands for, exactly.
    template <typename S>
    double number_of(storage_t<S> v) {
        return catenae::format_traits<S>::is_fixed_point ? static_cast<double>(v) / 134217728.0
                                                         : static_cast<double>(v);
    }

    /// What a word of a design in S stands for, a `g`: itself, or a Q5.26 integer's number.
    template <typename S, typename W>
    long double word_of(W word) {
        return catenae::format_traits<S>::is_fixed_point ? static_cast<long double>(word) / 67108864.0L
                                                         : static_cast<long double>(word);
    }

    // --- Shapes and layouts ----------------------------------------------------------------------

    /// One shape of crossover, for a typed test: its two stages and their designs.
    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Order>
    struct shape {
        using format = S;                                               ///< the format
        using sample = storage_t<S>;                                    ///< its values
        using filter = crossover_design<S, Bands, Order>;               ///< the static form's design
        using ramped = ramped_crossover_design<S, Bands, Order>;        ///< the moving form's
        using steps  = crossover<S, Ch, Bands, Order, redesign::steps>; ///< the static form
        using ramps  = crossover<S, Ch, Bands, Order, redesign::ramps>; ///< the moving form
        using spec   = crossover_spec<S, Bands>;                        ///< what both are made from

        static constexpr std::size_t ch     = Ch;        ///< channels in
        static constexpr std::size_t bands  = Bands;     ///< bands out
        static constexpr std::size_t order  = Order;     ///< each crossover's
        static constexpr std::size_t splits = Bands - 1; ///< how many crossovers
    };

    /// A crossover's shape and form, read from its type.
    template <typename Stage>
    struct shape_of;

    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Order, redesign Form>
    struct shape_of<crossover<S, Ch, Bands, Order, Form>> : shape<S, Ch, Bands, Order> {
        static constexpr redesign form = Form;
    };

    /// Whether a crossover of this shape and form is a type that compiles: its design is within the
    /// configuration's budget. The target's own answer: a design's two tails are `std::size_t`, so a 32-bit
    /// target holds a few more words than the card's counts, which are a 64-bit one's.
    template <typename S, std::size_t Bands, std::size_t Order, redesign Form = redesign::ramps>
    constexpr bool fits() {
        return (Form == redesign::ramps ? sizeof(ramped_crossover_design<S, Bands, Order>)
                                        : sizeof(crossover_design<S, Bands, Order>))
               <= catenae::max_configuration_bytes;
    }

    /// `f` of each count of `Counts`, as a constant: `over<2, 3, 5>([](auto n) { ... n.value ... })`,
    /// the count of bands of a stage a constant expression in it.
    template <std::size_t... Counts, typename F>
    void over(F f) {
        (f(std::integral_constant<std::size_t, Counts>{}), ...);
    }

    /// How the corners of n bands lie, at 48 kHz: `octave`, the n - 1 lowest band edges of the octaves
    /// from 31.6 Hz, 44.7 Hz the first; `third`, a third of an octave apart about 1 kHz; `low_third`, a
    /// third of an octave apart from 22.4 Hz; `wide`, evenly in the logarithm from 40 Hz to 12 kHz, or
    /// at their geometric mean for two bands.
    enum class layout { octave, third, low_third, wide };

    constexpr std::array<layout, 4> every_layout = {layout::octave, layout::third, layout::low_third, layout::wide};

    inline const char* name_of(layout which) {
        constexpr std::array<const char*, 4> names = {"octave", "third", "low third", "wide"};
        return names[static_cast<std::size_t>(which)];
    }

    /// The corners of `bands` bands in a layout, in hertz.
    inline std::vector<double> hertz_of(layout which, std::size_t bands) {
        const double        n = static_cast<double>(bands);
        std::vector<double> out(bands - 1);
        for (std::size_t i = 0; i < out.size(); ++i) {
            const double at = static_cast<double>(i);
            switch (which) {
            case layout::octave:
                out[i] = 1000.0 * std::pow(10.0, 0.3 * (at - 5.0) + 0.15);
                break;
            case layout::third:
                out[i] = 1000.0 * std::pow(10.0, 0.1 * (at - (n - 2.0) / 2.0));
                break;
            case layout::low_third:
                out[i] = 1000.0 * std::pow(10.0, 0.1 * (at - 17.0) + 0.05);
                break;
            case layout::wide:
                out[i] = bands == 2 ? std::sqrt(40.0 * 12000.0) : 40.0 * std::pow(300.0, at / (n - 2.0));
                break;
            }
        }
        return out;
    }

    /// The spec whose corners are these, in hertz at 48 kHz, each rounded to the type a spec of S is in.
    template <typename S, std::size_t Bands>
    crossover_spec<S, Bands> spec_of(const std::vector<double>& hertz) {
        crossover_spec<S, Bands> spec{};
        EXPECT_EQ(hertz.size(), Bands - 1);
        for (std::size_t i = 0; i < Bands - 1 && i < hertz.size(); ++i) {
            spec.frequency[i] = static_cast<typename crossover_spec<S, Bands>::real>(hertz[i] / rate);
        }
        return spec;
    }

    template <typename S, std::size_t Bands>
    crossover_spec<S, Bands> spec_of(layout which) {
        return spec_of<S, Bands>(hertz_of(which, Bands));
    }

    // --- Makers ----------------------------------------------------------------------------------

    /// The static form's design of `spec`, which the test expects to be made; one refused is that one
    /// failed expectation, and the test goes on with the default spec's.
    template <typename S, std::size_t Bands, std::size_t Order>
    crossover_design<S, Bands, Order> filter_of(const crossover_spec<S, Bands>& spec) {
        const auto made = crossover_design<S, Bands, Order>::from_spec(spec);
        EXPECT_TRUE(made.has_value()) << name_of<S>() << ", " << Bands << " bands, order " << Order;
        return made.has_value() ? *made : *crossover_design<S, Bands, Order>::from_spec({});
    }

    template <typename S, std::size_t Bands, std::size_t Order>
    crossover_design<S, Bands, Order> filter_of(layout which) {
        return filter_of<S, Bands, Order>(spec_of<S, Bands>(which));
    }

    /// The design of either form that runs `filter`, reached over `ramp_frames` by the moving one; the
    /// static one has no length and leaves it out.
    template <typename Stage>
    typename Stage::design_type design_for(const typename shape_of<Stage>::filter& filter,
                                           std::uint32_t                           ramp_frames = 0) {
        if constexpr (shape_of<Stage>::form == redesign::ramps) {
            return typename Stage::design_type(filter, ramp_frames);
        }
        else {
            static_cast<void>(ramp_frames);
            return filter;
        }
    }

    /// What `Stage::from_spec()` gives of `spec` for a crossover of either form: the stage, or the
    /// designer's status.
    template <typename Stage>
    catenae::expected<Stage, catenae::status> asked_for(const typename Stage::spec_type& spec,
                                                        std::uint32_t                    ramp_frames = 0) {
        if constexpr (shape_of<Stage>::form == redesign::ramps) {
            return Stage::from_spec(spec, ramp_frames);
        }
        else {
            static_cast<void>(ramp_frames);
            return Stage::from_spec(spec);
        }
    }

    /// The stage of either form of `spec`, the default one's if none is named, which the test expects to
    /// be made.
    template <typename Stage>
    Stage stage_of(const typename Stage::spec_type& spec = {}, std::uint32_t ramp_frames = 0) {
        const auto made = asked_for<Stage>(spec, ramp_frames);
        EXPECT_TRUE(made.has_value());
        return made.has_value() ? *made : *asked_for<Stage>({}, ramp_frames);
    }

    // --- Bits ------------------------------------------------------------------------------------

    /// A value's bits.
    template <typename T>
    std::uint64_t bits_of(T x) {
        static_assert(std::is_trivially_copyable<T>::value && sizeof(T) <= sizeof(std::uint64_t),
                      "a value of 64 bits at most");
        std::uint64_t out = 0;
        std::memcpy(&out, &x, sizeof(T));
        return out;
    }

    /// How many of `n` values differ in a bit.
    template <typename T>
    std::size_t differing(const T* a, const T* b, std::size_t n) {
        std::size_t out = 0;
        for (std::size_t i = 0; i < n; ++i) {
            out += bits_of(a[i]) != bits_of(b[i]) ? std::size_t{1} : std::size_t{0};
        }
        return out;
    }

    /// How many values of two runs differ in a bit; two runs of different lengths differ in all of them.
    template <typename T>
    std::size_t differing(const std::vector<T>& a, const std::vector<T>& b) {
        return a.size() == b.size() ? differing(a.data(), b.data(), a.size()) : a.size() + b.size();
    }

    template <typename T, std::size_t N>
    std::size_t differing(const std::array<T, N>& a, const std::array<T, N>& b) {
        return differing(a.data(), b.data(), N);
    }

    /// How many words of two designs' differ in a bit.
    template <typename T, std::size_t W, std::size_t N>
    std::size_t differing(const std::array<std::array<T, W>, N>& a, const std::array<std::array<T, W>, N>& b) {
        std::size_t out = 0;
        for (std::size_t i = 0; i < N; ++i) {
            out += differing(a[i], b[i]);
        }
        return out;
    }

    /// How many values of two states of one form differ in a bit, member by member: a state of doubles
    /// has padding after its count, which no copy promises.
    template <typename Stage>
    std::size_t differing_states(const typename Stage::state& a, const typename Stage::state& b) {
        std::size_t out = differing(a.ic, b.ic);
        if constexpr (shape_of<Stage>::form == redesign::ramps) {
            out += differing(a.goal, b.goal) + differing(a.step, b.step);
            if constexpr (!catenae::format_traits<typename shape_of<Stage>::format>::is_fixed_point) {
                out += differing(a.floor, b.floor); // a fixed ramp stays between its ends, and holds none
            }
            out += a.remaining != b.remaining ? std::size_t{1} : std::size_t{0};
        }
        return out;
    }

    // --- Signals ---------------------------------------------------------------------------------

    /// Values in [-1, 1) from a 32-bit xorshift of the test's own, the same on every target.
    class noise {
      public:
        explicit noise(std::uint32_t seed)
        : m_state(seed == 0 ? 0x9E3779B9U : seed) {}

        double next() {
            m_state ^= m_state << 13U;
            m_state ^= m_state >> 17U;
            m_state ^= m_state << 5U;
            return static_cast<double>(m_state) / 2147483648.0 - 1.0;
        }

      private:
        std::uint32_t m_state;
    };


    /// `values` values of `noise` within `peak`: a value for each channel of a frame.
    template <typename S>
    std::vector<storage_t<S>> noise_of(std::size_t values, std::uint32_t seed, double peak = 0.5) {
        noise                     source(seed);
        std::vector<storage_t<S>> out(values);
        for (storage_t<S>& v : out) {
            v = value_of<S>(peak * source.next());
        }
        return out;
    }

    // --- A stage and its state -------------------------------------------------------------------

    /// A crossover of either form with its state, reset at construction.
    template <typename Stage>
    struct rig {
        using format = typename shape_of<Stage>::format;
        using sample = typename shape_of<Stage>::sample;
        using filter = typename shape_of<Stage>::filter;

        static constexpr std::size_t ch    = shape_of<Stage>::ch;
        static constexpr std::size_t bands = shape_of<Stage>::bands;
        static constexpr std::size_t wide  = bands * ch; ///< values a frame of the output

        Stage                 stage;
        typename Stage::state st{};

        explicit rig(const Stage& made)
        : stage(made) {
            reset();
        }

        /// One of `goal`, whose moving form holds a length of 0.
        explicit rig(const filter& goal)
        : rig(Stage(design_for<Stage>(goal))) {}

        void reset() {
            catenae::stage_traits<Stage>::reset(stage, st);
        }

        /// A new design between calls, ramped to over `ramp_frames` by the moving form.
        void set(const filter& goal, std::uint32_t ramp_frames = 0) {
            stage.set_design(design_for<Stage>(goal, ramp_frames));
        }

        /// `frames` frames of `in` to `out`, in one call.
        void run(const sample* in, std::size_t frames, sample* out) {
            catenae::no_workspace ws{};
            const std::size_t     got = stage.run(st, ws, catenae::span<const sample>(in, frames * ch),
                                                  catenae::span<sample>(out, frames * wide));
            EXPECT_EQ(got, frames);
        }

        /// Every frame of `in`, in one call. Out of line: inlined at -O3, GCC 13 warns of a null pointer
        /// in the vector it makes.
        CATENAE_NOINLINE std::vector<sample> run(const std::vector<sample>& in) {
            std::vector<sample> out(in.size() * bands);
            run(in.data(), in.size() / ch, out.data());
            return out;
        }

        /// Every frame of `in`, in calls of the lengths of `split`, taken round.
        std::vector<sample> run(const std::vector<sample>& in, const std::vector<std::size_t>& split) {
            const std::size_t   total = in.size() / ch;
            std::vector<sample> out(in.size() * bands);
            std::size_t         call = 0;
            for (std::size_t at = 0; at < total; ++call) {
                const std::size_t n = std::min(split[call % split.size()], total - at);
                run(in.data() + at * ch, n, out.data() + at * wide);
                at += n;
            }
            return out;
        }

        /// `frames` frames of one value on every channel, a piece at a time; what they gave is not kept.
        void hold(sample value, std::size_t frames) {
            const std::size_t         piece = std::min(frames, std::size_t{1024});
            const std::vector<sample> in(piece * ch, value);
            std::vector<sample>       out(piece * wide);
            for (std::size_t left = frames; left > 0;) {
                const std::size_t n = std::min(left, piece);
                run(in.data(), n, out.data());
                left -= n;
            }
        }

        /// What an impulse of 1 on every channel gives from here, `frames` frames of the output.
        std::vector<sample> impulse(std::size_t frames) {
            std::vector<sample> in(frames * ch, sample{0});
            std::fill(in.begin(), in.begin() + static_cast<std::ptrdiff_t>(frames == 0 ? 0 : ch),
                      value_of<format>(1.0));
            return run(in);
        }
    };


    /// Channel `c` of the bands' plain sum of one frame of a crossover's output, added from band 0 up as
    /// `band_sum` adds them: in Q4.27 exactly, and held to the format once.
    template <std::size_t Bands, std::size_t Ch = 1, typename S>
    S sum_of(const S* frame, std::size_t c = 0) {
        using wide = std::conditional_t<std::is_integral<S>::value, std::int64_t, S>;
        wide sum   = frame[c];
        for (std::size_t b = 1; b < Bands; ++b) {
            sum += frame[b * Ch + c];
        }
        if constexpr (std::is_integral<S>::value) {
            const std::int64_t least = std::numeric_limits<S>::min();
            const std::int64_t most  = std::numeric_limits<S>::max();
            return static_cast<S>(std::min(std::max(sum, least), most));
        }
        else {
            return sum;
        }
    }

    /// Every frame's sum, channel by channel.
    template <std::size_t Bands, std::size_t Ch = 1, typename S>
    std::vector<S> sums_of(const std::vector<S>& out) {
        std::vector<S> sums(out.size() / Bands);
        for (std::size_t i = 0; i < sums.size(); ++i) {
            sums[i] = sum_of<Bands, Ch>(out.data() + i / Ch * Bands * Ch, i % Ch);
        }
        return sums;
    }

    // --- The tree, worked by hand ----------------------------------------------------------------

    /// The tree worked by hand, section by section, from the card and the literature: any count of bands
    /// at any order, its shape found as it runs. Its memory is taken in the order it is first met, which is
    /// the order a state's is promised in.
    template <typename S>
    class tree_by_hand {
      public:
        tree_by_hand(const std::vector<S>& g, std::size_t order)
        : m_g(g)
        , m_inverted(order % 4 == 2) {
            const std::size_t n = order % 2 != 0 ? order : order / 2; // the Butterworth's order
            std::vector<S>    pairs;                                  // its pairs' k, the sharpest last
            for (std::size_t i = 0; i < n / 2; ++i) {
                pairs.push_back(catenae::detail::butterworth_k<S>(n, i));
            }
            if (n % 2 != 0) {
                m_side.push_back(order % 2 != 0 ? S(0) : S(2)); // the real pole, or two of them as a pair of Q 1/2
            }
            for (std::size_t run = 0; run < (order % 2 != 0 ? std::size_t{1} : std::size_t{2}); ++run) {
                m_side.insert(m_side.end(), pairs.begin(), pairs.end());
            }
            if (m_inverted) {
                m_allpass.push_back(S(0));
            }
            for (std::size_t i = 0; i < pairs.size(); ++i) {
                // At an odd order 1 + s^N is 0 at every other pole, which is no part of the all-pass: at a
                // pole s^N is -1 or 1.
                const double angle =
                    0.5 * pi + pi * static_cast<double>(2 * (pairs.size() - 1 - i) + 1) / static_cast<double>(2 * n);
                if (order % 2 == 0 || std::cos(static_cast<double>(n) * angle) > 0.0) {
                    m_allpass.push_back(pairs[i]);
                }
            }
        }

        /// One frame of one channel: its bands, the lowest first.
        std::vector<S> frame(S x) {
            m_at       = 0;
            m_sections = 0;
            std::vector<S> out(m_g.size() + 1);
            range(0, m_g.size(), x, out);
            return out;
        }

        /// One value a first-order section and two a second-order one, in the order the tree meets them.
        const std::vector<S>& memory() const {
            return m_memory;
        }

        /// How many sections the last frame ran.
        std::size_t sections() const {
            return m_sections;
        }

      private:
        struct nodes {
            S low;
            S high;
            S all;
        };

        /// The next section of the tree, at crossover `s`: trapezoidal, its words derived from `g` here, of
        /// second order with this `k` or, with none, of first.
        nodes section(std::size_t s, S k, S x) {
            const bool        first  = !(k > S(0));
            const std::size_t values = first ? 1 : 2;
            ++m_sections;
            if (m_at == m_memory.size()) {
                m_memory.resize(m_at + values, S(0));
            }
            S&      ic1 = m_memory[m_at];
            S&      ic2 = m_memory[m_at + values - 1];
            const S g   = m_g[s];
            m_at += values;
            if (first) {
                const S big = g / (S(1) + g);
                const S v   = big * (x - ic1);
                const S low = v + ic1;
                ic1         = low + v;
                return {low, x - low, low - (x - low)};
            }
            const S a1 = S(1) / (S(1) + g * (g + k));
            const S a2 = g * a1;
            const S v3 = x - ic2;
            const S v1 = a1 * ic1 + a2 * v3;
            const S v2 = ic2 + g * v1;
            ic1        = S(2) * v1 - ic1;
            ic2        = S(2) * v2 - ic2;
            return {v2, (x - k * v1) - v2, x - (S(2) * k) * v1};
        }

        /// The all-pass of crossover `s`: its sections, each once.
        S allpass(std::size_t s, S x) {
            for (const S k : m_allpass) {
                x = section(s, k, x).all;
            }
            return x;
        }

        /// The crossovers `[lo, hi)`: the bands lo to hi of `x`.
        void range(std::size_t lo, std::size_t hi, S x, std::vector<S>& out) {
            if (lo == hi) {
                out[lo] = x;
                return;
            }
            const std::size_t between = hi - lo;
            const std::size_t mid     = between % 2 == 0 ? lo + between / 2 - 1 : lo + between / 2;
            const nodes       shared  = section(mid, m_side.front(), x);
            S                 low     = shared.low;
            S                 high    = shared.high;
            for (std::size_t j = 1; j < m_side.size(); ++j) {
                low = section(mid, m_side[j], low).low;
            }
            for (std::size_t j = 1; j < m_side.size(); ++j) {
                high = section(mid, m_side[j], high).high;
            }
            high = m_inverted ? -high : high;
            for (std::size_t s = mid + 1; s < hi; ++s) {
                low = allpass(s, low);
            }
            for (std::size_t s = lo; s < mid; ++s) {
                high = allpass(s, high);
            }
            range(lo, mid, low, out);
            range(mid + 1, hi, high, out);
        }

        std::vector<S> m_g;
        bool           m_inverted;
        std::vector<S> m_side;    ///< each section's k, 0 of a first-order one
        std::vector<S> m_allpass; ///< the same
        std::vector<S> m_memory;
        std::size_t    m_at       = 0;
        std::size_t    m_sections = 0;
    };


    /// The static form of `Bands` bands against that tree, bit for bit: every band of every frame, and
    /// then the memory, value by value in its order.
    template <typename S, std::size_t Bands, std::size_t Order>
    void is_the_tree_by_hand() {
        const auto                                          filter = filter_of<S, Bands, Order>(layout::wide);
        rig<crossover<S, 1, Bands, Order, redesign::steps>> mine(filter);
        const auto                                          g = filter.g();
        tree_by_hand<S>                                     hand(std::vector<S>(g.begin(), g.end()), Order);
        const std::vector<S>                                in  = noise_of<S>(256, 61);
        const std::vector<S>                                out = mine.run(in);
        std::size_t                                         bad = 0;
        for (std::size_t f = 0; f < in.size(); ++f) {
            bad += differing(hand.frame(in[f]).data(), out.data() + f * Bands, Bands);
        }
        EXPECT_EQ(bad, 0U) << name_of<S>() << ", " << Bands << " bands, order " << Order;
        const auto& memory = mine.st.ic[0];
        ASSERT_EQ(hand.memory().size(), memory.size());
        EXPECT_EQ(differing(hand.memory().data(), memory.data(), memory.size()), 0U)
            << "the memory, " << name_of<S>() << ", " << Bands << " bands, order " << Order;
    }

    // --- A ramp, worked ---------------------------------------------------------------------------

    /// A ramp worked as the requirement words it, apart from the stage: from the `g` the last frame ran
    /// to those of `goal`, over `length` frames.
    template <typename Filter>
    struct worked_ramp {
        using gs_type = decltype(std::declval<const Filter&>().g());
        using value   = typename gs_type::value_type;

        gs_type       from;
        Filter        goal;
        std::uint32_t length;

        /// Crossover `s`'s `g` in frame `i`, from 0, before it is held at the lesser of the ramp's ends. In
        /// Q4.27 the step has 30 more bits than a word and is rounded toward zero, and what is left to go is
        /// rounded down.
        value unheld(std::size_t s, std::uint32_t i) const {
            if constexpr (std::is_integral<value>::value) {
                constexpr std::int64_t one  = std::int64_t{1} << 30U;
                const std::int64_t     step = (std::int64_t{goal.g()[s]} - from[s]) * one / std::int64_t{length};
                const std::int64_t     left = step * std::int64_t{length - 1 - i};
                const std::int64_t     down = left >= 0 ? left / one : -((one - 1 - left) / one);
                return static_cast<value>(goal.g()[s] - down);
            }
            else {
                const value step = (goal.g()[s] - from[s]) / static_cast<value>(length);
                return goal.g()[s] - step * static_cast<value>(length - 1 - i);
            }
        }

        /// The `g` frame `i` runs.
        gs_type at(std::uint32_t i) const {
            gs_type g{};
            for (std::size_t s = 0; s < g.size(); ++s) {
                g[s] = std::max(unheld(s, i), std::min(from[s], goal.g()[s]));
            }
            return g;
        }

        /// The static form's design of frame `i`: the new design's own from the last frame on.
        Filter filter(std::uint32_t i) const {
            return i + 1 >= length ? goal : Filter::from_table(at(i), goal.numbers());
        }
    };


    /// The moving form beside the static one, a frame at a time over one input: how many bits of their
    /// outputs and memories differ.
    template <typename Shape>
    struct side_by_side {
        using format  = typename Shape::format;
        using sample  = typename Shape::sample;
        using filter  = typename Shape::filter;
        using ramp    = worked_ramp<filter>;
        using gs_type = typename ramp::gs_type;

        rig<typename Shape::ramps> moving;
        rig<typename Shape::steps> still;
        noise                      source{59};

        explicit side_by_side(const filter& at)
        : moving(at)
        , still(at) {}

        /// One frame through each, the static form's design `now`.
        std::size_t frame(const filter& now) {
            std::array<sample, Shape::ch>                in{};
            std::array<sample, Shape::ch * Shape::bands> x{};
            std::array<sample, Shape::ch * Shape::bands> y{};
            for (sample& v : in) {
                v = value_of<format>(0.5 * source.next());
            }
            still.set(now);
            moving.run(in.data(), 1, x.data());
            still.run(in.data(), 1, y.data());
            return differing(x, y) + differing(moving.st.ic, still.st.ic);
        }

        std::size_t rest(const filter& at, std::size_t frames) {
            std::size_t wrong = 0;
            for (std::size_t i = 0; i < frames; ++i) {
                wrong += frame(at);
            }
            return wrong;
        }

        /// The first `frames` frames of a ramp, whose count the state is held to.
        std::size_t run(const ramp& r, std::uint32_t frames) {
            std::size_t wrong = 0;
            for (std::uint32_t i = 0; i < frames; ++i) {
                wrong += frame(r.filter(i));
                EXPECT_EQ(moving.st.remaining, i + 1 < r.length ? r.length - 1 - i : 0U) << "frame " << i;
            }
            return wrong;
        }
    };

    /// Three channels in one stage, at rest and through a new design, against each channel in a stage of
    /// one.
    template <typename S, std::size_t Bands, std::size_t Order, redesign Form>
    void channels_are_their_own() {
        using sample                     = storage_t<S>;
        constexpr std::size_t     ch     = 3;
        constexpr std::size_t     frames = 600;
        const auto                first  = filter_of<S, Bands, Order>(layout::wide);
        const auto                second = filter_of<S, Bands, Order>(layout::third);
        const std::vector<sample> in     = noise_of<S>(frames * ch, 67);
        const auto                played = [&](auto& mine, const std::vector<sample>& x) -> std::vector<sample> {
            const std::size_t   half = x.size() / 2;
            const auto          at   = x.begin() + static_cast<std::ptrdiff_t>(half);
            std::vector<sample> out  = mine.run(std::vector<sample>(x.begin(), at));
            mine.set(second, 100);
            const std::vector<sample> rest = mine.run(std::vector<sample>(at, x.end()));
            out.insert(out.end(), rest.begin(), rest.end());
            return out;
        };
        rig<crossover<S, ch, Bands, Order, Form>> together(first);
        const std::vector<sample>                 out = played(together, in);
        for (std::size_t c = 0; c < ch; ++c) {
            std::vector<sample> mine(frames);
            for (std::size_t f = 0; f < frames; ++f) {
                mine[f] = in[f * ch + c];
            }
            rig<crossover<S, 1, Bands, Order, Form>> alone(first);
            const std::vector<sample>                want = played(alone, mine);
            std::size_t                              bad  = 0;
            for (std::size_t f = 0; f < frames; ++f) {
                for (std::size_t b = 0; b < Bands; ++b) {
                    bad += bits_of(want[f * Bands + b]) != bits_of(out[(f * Bands + b) * ch + c]) ? std::size_t{1}
                                                                                                  : std::size_t{0};
                }
            }
            EXPECT_EQ(bad, 0U) << name_of(Form) << ", channel " << c;
        }
    }

    /// `Shape`'s design with its lowest corner at `lowest` hertz and each next one `apart` times it.
    template <typename Shape>
    typename Shape::filter corners(double lowest, double apart) {
        std::vector<double> hertz(Shape::splits);
        double              at = lowest;
        for (double& hz : hertz) {
            hz = at;
            at *= apart;
        }
        return filter_of<typename Shape::format, Shape::bands, Shape::order>(
            spec_of<typename Shape::format, Shape::bands>(hertz));
    }

    // --- What a pin is of ------------------------------------------------------------------------

    /// The bits of a run: FNV-1a-64 over its sample words, one word a step (a pin).
    template <typename S>
    std::uint64_t fingerprint(const std::vector<S>& values) {
        std::uint64_t h = 0xCBF29CE484222325ull;
        for (const S v : values) {
            h ^= bits_of(v);
            h *= 0x100000001B3ull;
        }
        return h;
    }

    /// The pinned designs' `g`, as literals, so that no maths library is in a pin: B - 1 of a list, taken
    /// evenly. No corner is so low that a value of the runs is subnormal.
    template <typename S, std::size_t Bands>
    typename crossover_design<S, Bands>::gs_type pinned_g(bool second) {
        constexpr std::array<std::array<double, 15>, 2> lists = {
            {{{0.03, 0.043, 0.061, 0.087, 0.12, 0.18, 0.25, 0.36, 0.51, 0.73, 1.0, 1.5, 2.1, 3.0, 4.3}},
             {{0.05, 0.07, 0.1, 0.11, 0.2, 0.21, 0.3, 0.5, 0.52, 0.9, 1.4, 1.6, 2.9, 3.1, 6.5}}}};
        typename crossover_design<S, Bands>::gs_type g{};
        for (std::size_t s = 0; s < Bands - 1; ++s) {
            const double one = lists[second ? 1 : 0][Bands == 2 ? 7 : s * 14 / (Bands - 2)];
            if constexpr (std::is_same<S, catenae::q4_27>::value) {
                g[s] = static_cast<std::int32_t>(one * 67108864.0 + 0.5); // Q5.26, rounded
            }
            else {
                g[s] = static_cast<S>(one);
            }
        }
        return g;
    }

    /// One pinned run, 1,024 frames from reset: the first design for 300 and then the second, which the
    /// moving form ramps to over 400 and rests at for the last 324.
    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Order, redesign Form>
    std::uint64_t pinned() {
        using filter                                   = crossover_design<S, Bands, Order>;
        constexpr std::size_t                     head = 300 * Ch;
        const std::vector<storage_t<S>>           in   = noise_of<S>(1024 * Ch, 71);
        std::vector<storage_t<S>>                 out(in.size() * Bands);
        rig<crossover<S, Ch, Bands, Order, Form>> mine(filter::from_table(pinned_g<S, Bands>(false), {}));
        mine.run(in.data(), 300, out.data());
        mine.set(filter::from_table(pinned_g<S, Bands>(true), {}), 400);
        mine.run(in.data() + head, 724, out.data() + head * Bands);
        return fingerprint(out);
    }

    // --- The closed form -------------------------------------------------------------------------

    using complex_long = std::complex<long double>;

    /// The response the bands of a crossover have in exact arithmetic. A crossover of `g` is, at a tone
    /// of `nu` cycles per sample, the analogue prototype at s = j tan(pi nu) / g. With B_n the
    /// Butterworth's polynomial of order n, a split of even order 2n is 1 / B_n(s)^2 and
    /// (-s^2)^n / B_n(s)^2, Linkwitz and Riley's, its high side inverted where n is odd; one of odd order
    /// N is 1 / B_N(s) and s^N / B_N(s), Butterworth's. The two sides sum to an all-pass; a range is split
    /// at its middle crossover, the smaller half below it, and a side that does not pass a split passes
    /// that split's sum.
    class closed_form {
      public:
        closed_form(std::vector<long double> g, std::size_t order)
        : m_g(std::move(g))
        , m_order(order) {
            EXPECT_TRUE(order >= 1 && order <= 16) << order;
        }

        /// The one of a design's `g` words, at any corners the format rounded them to.
        template <typename S, std::size_t Bands, std::size_t Order>
        explicit closed_form(const crossover_design<S, Bands, Order>& design)
        : m_order(Order) {
            for (const auto g : design.g()) {
                m_g.push_back(word_of<S>(g));
            }
        }

        /// Every crossover's `g`, ascending.
        const std::vector<long double>& g() const {
            return m_g;
        }

        /// Every band's response at `nu`, the lowest first.
        std::vector<complex_long> bands(long double nu) const {
            std::vector<complex_long> out(m_g.size() + 1);
            walk(0, m_g.size(), complex_long(1.0L), std::tan(pi_long * nu), out);
            return out;
        }

        /// Their sum's: of magnitude 1.
        complex_long sum(long double nu) const {
            complex_long out(0.0L);
            for (const complex_long& band : bands(nu)) {
                out += band;
            }
            return out;
        }

        /// The sum's group delay in frames where tan(pi nu) is `t`, 0 at DC and 1e7 as good as Nyquist. An
        /// even order's all-pass is B(-s) / B(s), whose delay is twice the Butterworth's. An odd one's is
        /// (1 + s^N) / B(s), whose delay is the Butterworth's less what the numerator's phase, the arc
        /// tangent of x^N with the sign of j^N / j, turns by.
        long double delay_at(long double t) const {
            long double frames = 0.0L;
            for (const long double g : m_g) {
                const long double x     = t / g;
                const long double scale = (1.0L + t * t) / g; // of a phase's derivative in x, twice over
                for (std::size_t i = 0; i < pairs(); ++i) {
                    const long double k = damping(i);
                    const long double d = (1.0L - x * x) * (1.0L - x * x) + k * k * x * x;
                    frames += scale * k * (1.0L + x * x) / d * (is_odd() ? 0.5L : 1.0L);
                }
                if (has_pole()) {
                    frames += scale / (1.0L + x * x) * (is_odd() ? 0.5L : 1.0L);
                }
                if (is_odd()) {
                    // x^(N - 1) / (1 + x^2N), over its largest power where that would pass the type's range.
                    const auto        n = static_cast<long double>(m_order);
                    const long double y = x > 1.0L ? 1.0L / x : x;
                    const long double turn =
                        std::pow(y, x > 1.0L ? n + 1.0L : n - 1.0L) / (1.0L + std::pow(y, 2.0L * n));
                    frames -= scale * 0.5L * n * turn * (m_order % 4 == 1 ? 1.0L : -1.0L);
                }
            }
            return frames;
        }

      private:
        bool is_odd() const {
            return m_order % 2 != 0;
        }

        /// The order of the Butterworth a side runs, once or twice.
        std::size_t prototype() const {
            return is_odd() ? m_order : m_order / 2;
        }

        std::size_t pairs() const {
            return prototype() / 2;
        }

        bool has_pole() const {
            return prototype() % 2 != 0;
        }

        /// The Butterworth's s^2 + k s + 1, its `k` of pair `i`.
        long double damping(std::size_t i) const {
            return 2.0L
                   * std::sin(pi_long * static_cast<long double>(2 * i + 1)
                              / static_cast<long double>(2 * prototype()));
        }

        /// The low side's response at s = j x.
        complex_long low(long double x) const {
            complex_long once(1.0L);
            for (std::size_t i = 0; i < pairs(); ++i) {
                once /= complex_long(1.0L - x * x, damping(i) * x);
            }
            if (has_pole()) {
                once /= complex_long(1.0L, x);
            }
            return is_odd() ? once : once * once;
        }

        /// The high side's: B is the same read from either end, so s^n / B(s) is 1 / B(1 / s), the low side's
        /// at 1 / s = j (-1 / x), and 0 at DC; inverted at 2, 6, 10 and 14.
        complex_long high(long double x) const {
            const complex_long side = x > 0.0L ? low(-1.0L / x) : complex_long(0.0L);
            return m_order % 4 == 2 ? -side : side;
        }

        void walk(std::size_t lo, std::size_t hi, complex_long x, long double t, std::vector<complex_long>& out) const {
            if (lo == hi) {
                out[lo] = x;
                return;
            }
            const std::size_t mid   = lo + (hi - lo - 1) / 2;
            complex_long      below = x * low(t / m_g[mid]);
            complex_long      above = x * high(t / m_g[mid]);
            for (std::size_t s = mid + 1; s < hi; ++s) {
                below *= low(t / m_g[s]) + high(t / m_g[s]);
            }
            for (std::size_t s = lo; s < mid; ++s) {
                above *= low(t / m_g[s]) + high(t / m_g[s]);
            }
            walk(lo, mid, below, t, out);
            walk(mid + 1, hi, above, t, out);
        }

        std::vector<long double> m_g;
        std::size_t              m_order;
    };


    // --- Measurements ----------------------------------------------------------------------------

    /// The gains of a crossover's bands and of their plain sum at one tone: a tone of peak 0.5 at `nu`
    /// cycles per sample through the static form, `settle` frames run and then `measure` frames fitted in
    /// double with a sine and a cosine by least squares. The input is fitted as the outputs are, and a
    /// gain is the quotient of the two, its angle the phase's advance. `[b]` is band b's and `[Bands]`
    /// the sum's.
    template <typename S, std::size_t Bands, std::size_t Order>
    std::array<std::complex<double>, Bands + 1> tone_gains(const crossover_design<S, Bands, Order>& design, double nu,
                                                           std::size_t settle, std::size_t measure) {
        constexpr std::size_t                               buffer = 512;
        rig<crossover<S, 1, Bands, Order, redesign::steps>> mine(design);
        std::vector<storage_t<S>>                           in(buffer);
        std::vector<storage_t<S>>                           out(buffer * Bands);
        std::vector<double>                                 sine(buffer);
        std::vector<double>                                 cosine(buffer);
        std::array<double, Bands + 2>                       ys{}; // each band, the sum and the input by the sine
        std::array<double, Bands + 2>                       yc{}; // and by the cosine
        double                                              ss    = 0.0;
        double                                              cc    = 0.0;
        double                                              sc    = 0.0;
        const std::size_t                                   total = settle + measure;
        for (std::size_t at = 0; at < total; at += buffer) {
            const std::size_t n = std::min(buffer, total - at);
            for (std::size_t i = 0; i < n; ++i) {
                const double turns = nu * static_cast<double>(at + i);
                const double phase = 2.0 * pi * (turns - std::floor(turns));
                sine[i]            = std::sin(phase);
                cosine[i]          = std::cos(phase);
                in[i]              = value_of<S>(0.5 * sine[i]);
            }
            mine.run(in.data(), n, out.data());
            for (std::size_t i = at < settle ? std::min(settle - at, n) : 0; i < n; ++i) {
                const storage_t<S>* const frame = out.data() + i * Bands;
                const auto                take  = [&](std::size_t j, storage_t<S> value) {
                    ys[j] += number_of<S>(value) * sine[i];
                    yc[j] += number_of<S>(value) * cosine[i];
                };
                for (std::size_t b = 0; b < Bands; ++b) {
                    take(b, frame[b]);
                }
                take(Bands, sum_of<Bands>(frame));
                take(Bands + 1, in[i]);
                ss += sine[i] * sine[i];
                cc += cosine[i] * cosine[i];
                sc += sine[i] * cosine[i];
            }
        }
        // A fitted a sin + b cos as the complex a + j b, since sin(x + p) = cos p sin x + sin p cos x: a
        // quotient of two is the gain between them.
        const double det    = ss * cc - sc * sc;
        const auto   fitted = [&](std::size_t j) {
            return std::complex<double>((ys[j] * cc - yc[j] * sc) / det, (yc[j] * ss - ys[j] * sc) / det);
        };
        std::array<std::complex<double>, Bands + 1> gains{};
        for (std::size_t j = 0; j <= Bands; ++j) {
            gains[j] = fitted(j) / fitted(Bands + 1);
        }
        return gains;
    }

    /// `n` tones from `low` to `high` hertz, evenly in the logarithm, in cycles per sample.
    inline std::vector<double> tones(std::size_t n, double low, double high) {
        std::vector<double> out(n);
        for (std::size_t i = 0; i < n; ++i) {
            out[i] = low * std::pow(high / low, static_cast<double>(i) / static_cast<double>(n - 1)) / rate;
        }
        return out;
    }

    /// Every band's response at each of `at`, the transform of the static form's impulse response, in
    /// double over `frames` frames of it.
    template <std::size_t Bands, std::size_t Order>
    std::vector<std::array<std::complex<double>, Bands>> responses(const crossover_design<double, Bands, Order>& design,
                                                                   const std::vector<double>& at, std::size_t frames) {
        rig<crossover<double, 1, Bands, Order, redesign::steps>> mine(design);
        std::vector<std::array<std::complex<double>, Bands>>     out(at.size());
        std::vector<std::complex<double>>                        turn(at.size(), {1.0, 0.0});
        std::vector<std::complex<double>>                        step;
        for (const double nu : at) {
            step.push_back(std::polar(1.0, -2.0 * pi * nu));
        }
        std::array<double, Bands> h{};
        for (std::size_t n = 0; n < frames; ++n) {
            const double x = n == 0 ? 1.0 : 0.0;
            mine.run(&x, 1, h.data());
            for (std::size_t t = 0; t < at.size(); ++t) {
                const double re = turn[t].real();
                const double im = turn[t].imag();
                for (std::size_t b = 0; b < Bands; ++b) {
                    out[t][b] += std::complex<double>(h[b] * re, h[b] * im);
                }
                // Written out: a complex product asks after a not-a-number, which costs more than it.
                turn[t] = {re * step[t].real() - im * step[t].imag(), re * step[t].imag() + im * step[t].real()};
            }
        }
        return out;
    }

    /// The group delay in frames, at `nu` cycles per sample, of an impulse response: the real part of the
    /// quotient of the transform of n h[n] and that of h[n].
    template <typename S>
    double delay_of(const std::vector<S>& h, double nu) {
        std::complex<double> top(0.0, 0.0);
        std::complex<double> bottom(0.0, 0.0);
        for (std::size_t n = 0; n < h.size(); ++n) {
            const double               turns = nu * static_cast<double>(n);
            const double               phase = -2.0 * pi * (turns - std::floor(turns));
            const std::complex<double> term =
                static_cast<double>(h[n]) * std::complex<double>(std::cos(phase), std::sin(phase));
            top += static_cast<double>(n) * term;
            bottom += term;
        }
        return (top / bottom).real();
    }

    /// The most a crossover at rest makes of any input within full scale: the magnitudes of its impulse
    /// response added, over `frames` frames. `[b]` is band b's and `[Bands]` the sum's.
    template <typename S, std::size_t Bands, std::size_t Order>
    std::array<double, Bands + 1> loudest_at_rest(const crossover_design<S, Bands, Order>& design, std::size_t frames) {
        rig<crossover<S, 1, Bands, Order, redesign::steps>> mine(design);
        std::array<S, Bands>                                out{};
        std::array<double, Bands + 1>                       most{};
        for (std::size_t n = 0; n < frames; ++n) {
            const S x = n == 0 ? S{1} : S{0};
            mine.run(&x, 1, out.data());
            for (std::size_t b = 0; b < Bands; ++b) {
                most[b] += std::fabs(static_cast<double>(out[b]));
            }
            most[Bands] += std::fabs(static_cast<double>(sum_of<Bands>(out.data())));
        }
        return most;
    }

    /// What `loudest_move` finds of the bands' sum, over every input within full scale.
    struct move {
        double bound;  ///< the most an input can make it, the magnitudes of each frame's weights added
        double played; ///< what the input that does made it, when played
    };


    /// The loudest the bands' sum is in the `kept` frames from a new design on, over every input of +1 and
    /// -1: `from` run for `settle` frames, long enough for its response to be over, and then `to`, reached
    /// over `ramp_frames`, 0 a jump as the static form's is. A crossover whose design moves is still
    /// linear in its input, so what an impulse at each frame gives a frame after the move is that frame's
    /// weights, their magnitudes added are the most any input makes it, and their signs are that input,
    /// which is then played. It runs (settle + kept)^2 / 2 frames and holds kept (settle + kept) weights.
    template <typename S, std::size_t Bands, std::size_t Order>
    move loudest_move(const crossover_design<S, Bands, Order>& from, const crossover_design<S, Bands, Order>& to,
                      std::uint32_t ramp_frames, std::size_t settle, std::size_t kept) {
        const std::size_t total = settle + kept;
        std::vector<S>    weights(total * kept);
        std::vector<S>    in(total);
        std::vector<S>    out(total * Bands);
        // From frame `first` on: before it the input is 0 and so is the memory.
        const auto play = [&](std::size_t first) {
            rig<crossover<S, 1, Bands, Order, redesign::ramps>> mine(from);
            if (first < settle) {
                mine.run(in.data() + first, settle - first, out.data() + first * Bands);
            }
            mine.set(to, ramp_frames);
            mine.run(in.data() + settle, kept, out.data() + settle * Bands);
        };
        for (std::size_t m = 0; m < total; ++m) {
            std::fill(in.begin(), in.end(), S{0});
            in[m] = S{1};
            play(m);
            for (std::size_t n = 0; n < kept; ++n) {
                const std::size_t at   = settle + n;
                weights[n * total + m] = at < m ? S{0} : sum_of<Bands>(out.data() + at * Bands);
            }
        }
        move        found{0.0, 0.0};
        std::size_t row = 0;
        for (std::size_t n = 0; n < kept; ++n) {
            double sum = 0.0;
            for (std::size_t m = 0; m < total; ++m) {
                sum += std::fabs(static_cast<double>(weights[n * total + m]));
            }
            if (sum > found.bound) {
                found.bound = sum;
                row         = n;
            }
        }
        for (std::size_t m = 0; m < total; ++m) {
            in[m] = weights[row * total + m] < S{0} ? S{-1} : S{1};
        }
        play(0);
        found.played = std::fabs(static_cast<double>(sum_of<Bands>(out.data() + (settle + row) * Bands)));
        return found;
    }

    // --- The generic harness ---------------------------------------------------------------------

    /// The four generic checks of a stage or a chain: reset from any storage, exact counts, the arrival
    /// numbers, of a latency that is `exact` or not, and any split bit for bit.
    template <typename Stage>
    void meets_the_contract(const Stage& stage, bool exact) {
        EXPECT_TRUE(catenae_test::reset_ignores_storage(stage));
        EXPECT_TRUE(catenae_test::counts_are_exact(stage));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(stage, exact));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(stage));
    }

    /// The four on a crossover of the default spec, named where one fails.
    template <typename Stage>
    void crossover_meets_the_contract() {
        using form = shape_of<Stage>;
        SCOPED_TRACE(::testing::Message()
                     << name_of<typename form::format>() << ", " << name_of(form::form) << ", " << form::ch
                     << " channels, " << form::bands << " bands, order " << form::order);
        meets_the_contract(stage_of<Stage>(), false);
    }

    /// Both forms at each count of `Counts`, one at one channel and the other at two, which form at which
    /// turning with the count.
    template <typename S, std::size_t Order, std::size_t... Counts>
    void both_forms_meet_the_contract() {
        (crossover_meets_the_contract<crossover<S, 1 + Counts % 2, Counts, Order, redesign::steps>>(), ...);
        (crossover_meets_the_contract<crossover<S, 2 - Counts % 2, Counts, Order, redesign::ramps>>(), ...);
    }

} // namespace crossover_support

#endif // CATENAE_TESTS_CROSSOVER_SUPPORT_H
