// Copyright 2026 Timothy Place

/// @file test_nodes.cpp
/// @brief The kernel seam of sketch/nodes.h: a section's nodes against `catenae::svf` of the same
/// design, bit for bit; the first-order section against its closed form; the designer's pieces
/// against the library's designer; and the order tables against Butterworth's formula and against
/// the all-pass each split must sum to, for every order 1 to 16.
///
/// Throwaway (docs/sketches/multiband). A line that opens "[ seam ]" is a number seam/README.md
/// quotes.

#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <type_traits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/svf.h"
#include "catenae/svf_design.h"
#include "sketch/nodes.h"

namespace {

    using sketch::section;
    using sketch::section_kind;

    constexpr long double k_pi   = 3.141592653589793238462643383279502884L;
    constexpr bool        k_wide = std::numeric_limits<long double>::digits > std::numeric_limits<double>::digits;

    /// A count and a long double as printf takes them on every target: newlib's does not read
    /// `%zu` or `%Lf`.
    unsigned long count(std::size_t n) {
        return static_cast<unsigned long>(n);
    }

    double plain(long double x) {
        return static_cast<double>(x);
    }

    template <typename T>
    const char* name_of() {
        return sizeof(T) == 4 ? "float" : "double";
    }

    /// A value's bits.
    template <typename T>
    std::uint64_t bits_of(T x) {
        std::uint64_t out = 0;
        std::memcpy(&out, &x, sizeof(T));
        return out;
    }

    /// How two values stand: the same bits, zeros of two signs, or two numbers.
    enum class match { same, zero_sign, differs };

    template <typename T>
    match compare(T a, T b) {
        if (bits_of(a) == bits_of(b)) {
            return match::same;
        }
        // A zero of either sign: every bit but the sign's clear.
        const std::uint64_t sign = std::uint64_t{1} << (8 * sizeof(T) - 1);
        return ((bits_of(a) | bits_of(b)) & ~sign) == 0 ? match::zero_sign : match::differs;
    }

    /// Whether `got` is within `bound` of `want`, saying how far where it is not.
    ::testing::AssertionResult within(long double got, long double want, long double bound) {
        const long double off = std::fabs(got - want);
        if (off <= bound) {
            return ::testing::AssertionSuccess();
        }
        return ::testing::AssertionFailure()
               << static_cast<double>(got) << " is " << static_cast<double>(off) << " from "
               << static_cast<double>(want) << ", past " << static_cast<double>(bound);
    }

    /// A count of each.
    struct tally {
        std::size_t same      = 0;
        std::size_t zero_sign = 0;
        std::size_t differs   = 0;

        template <typename T>
        void add(T a, T b) {
            switch (compare(a, b)) {
            case match::same:
                ++same;
                break;
            case match::zero_sign:
                ++zero_sign;
                break;
            case match::differs:
                ++differs;
                break;
            }
        }
    };

    /// The test's signal: 3,000 frames of noise within half of full scale, a pause, an impulse of
    /// each sign, and silence to the end, so that zeros of both signs pass through.
    template <typename T>
    std::vector<T> signal(std::uint32_t seed) {
        std::vector<T> x(4096, T{0});
        for (std::size_t i = 0; i < 3000; ++i) {
            seed = seed * 1664525u + 1013904223u;
            x[i] = static_cast<T>(static_cast<double>(seed / 256u) / 16777216.0 - 0.5);
        }
        x[3400] = T{1};
        x[3700] = T{-1};
        x[3701] = -T{0};
        return x;
    }

    /// Calls f with each order 1 to 16 as a constant.
    template <typename F, std::size_t... I>
    void each_order(F&& f, std::index_sequence<I...>) {
        (f(std::integral_constant<std::size_t, I + 1>{}), ...);
    }

    template <typename F>
    void each_order(F&& f) {
        each_order(std::forward<F>(f), std::make_index_sequence<sketch::max_order>{});
    }

    constexpr std::array<double, 12> k_corners = {0.0002, 0.001, 0.004, 1.0 / 48.0, 0.05, 0.1,
                                                  0.2,    0.25,  0.3,   0.4,        0.45, 0.49};
    constexpr std::array<double, 6>  k_qs      = {0.5, 0.7071067811865476, 1.0, 2.0, 5.0, 20.0};

    // The seam is a constant expression where its arguments are.
    constexpr sketch::pair<float> k_derived = sketch::two_pole_derived(0.25f, 1.25f);
    constexpr float               k_tick    = [] {
        sketch::pair<float> ic{};
        return sketch::two_pole_tick(0.25f, 1.25f, k_derived, ic, 1.0f).low;
    }();
    static_assert(k_tick > 0.0f, "a frame is a constant expression");
    static_assert(sketch::split_sections<float, 4>().size() == 2, "LR4: Butterworth 2 twice");
    static_assert(sketch::split_sections<float, 8>().size() == 4, "LR8: Butterworth 4 twice");
    static_assert(sketch::split_sections<float, 3>().size() == 2, "order 3: a one-pole and a pair");
    static_assert(sketch::allpass_sections<float, 1>().size() == 0, "order 1 sums to its input");
    static_assert(sizeof(sketch::pair<float>) == 2 * sizeof(float), "a two-pole's memory: two values a channel");
    static_assert(std::is_same<sketch::pair<double>, std::array<double, 2>>::value, "the kernel's pair");

    template <typename T>
    class nodes_in : public ::testing::Test {};
    using reals = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(nodes_in, reals, );

    // --- The designer's pieces against the library's designer ---------------------------------

    TYPED_TEST(nodes_in, g_of_and_the_derived_words_are_the_library_designer_s) {
        using T              = TypeParam;
        std::size_t compared = 0;
        // 2,000 corners spaced evenly in the logarithm across the format's range, and its ends.
        const double low  = static_cast<double>(catenae::svf_min_frequency<T>);
        const double high = static_cast<double>(catenae::svf_max_frequency<T>);
        for (int i = 0; i <= 2000; ++i) {
            const T    f = i == 0      ? catenae::svf_min_frequency<T>
                           : i == 2000 ? catenae::svf_max_frequency<T>
                                       : static_cast<T>(low * std::pow(high / low, i / 2000.0));
            const T    q = static_cast<T>(k_qs[static_cast<std::size_t>(i) % k_qs.size()]);
            const auto d = catenae::svf_design<T, 1>::from_spec(catenae::svf_spec<T>{}.with_frequency(f).with_q(q));
            ASSERT_TRUE(d.has_value()) << "corner " << static_cast<double>(f);
            const T g = sketch::g_of(f);
            const T k = T{1} / q;
            EXPECT_EQ(bits_of(g), bits_of(d->rows()[0][0])) << "g at " << static_cast<double>(f);
            EXPECT_EQ(bits_of(k), bits_of(d->rows()[0][1]));
            const sketch::pair<T> derived = sketch::two_pole_derived(g, k);
            EXPECT_EQ(bits_of(derived[0]), bits_of(d->derived()[0][0]));
            EXPECT_EQ(bits_of(derived[1]), bits_of(d->derived()[0][1]));
            EXPECT_TRUE(sketch::two_pole_accepted(g, k));
            ++compared;
        }
        // A quarter of the rate is where the designer turns to the reciprocal: both sides of it.
        for (const T f : {T(0.25), std::nextafter(T(0.25), T(1)), std::nextafter(T(0.25), T(0))}) {
            const auto d = catenae::svf_design<T, 1>::from_spec(catenae::svf_spec<T>{}.with_frequency(f));
            ASSERT_TRUE(d.has_value());
            EXPECT_EQ(bits_of(sketch::g_of(f)), bits_of(d->rows()[0][0]));
            ++compared;
        }
        std::printf(
            "[ seam ] g_of, k and the derived pair against svf_design::from_spec, %s: %lu designs, every word the same bits\n",
            name_of<T>(), count(compared));
    }

    TYPED_TEST(nodes_in, the_butterworth_k_of_orders_2_4_and_8_are_the_library_designer_s) {
        using T                         = TypeParam;
        const catenae::svf_spec<T> spec = catenae::svf_spec<T>{}.with_frequency(T(0.1));
        const auto                 one  = catenae::svf_design<T, 1>::from_spec(spec);
        const auto                 two  = catenae::svf_design<T, 2>::from_spec(spec);
        const auto                 four = catenae::svf_design<T, 4>::from_spec(spec);
        ASSERT_TRUE(one.has_value() && two.has_value() && four.has_value());
        EXPECT_EQ(bits_of(sketch::butterworth_k<T>(2, 0)), bits_of(one->rows()[0][1]));
        for (std::size_t i = 0; i < 2; ++i) {
            EXPECT_EQ(bits_of(sketch::butterworth_k<T>(4, i)), bits_of(two->rows()[i][1])) << "order 4, pair " << i;
        }
        for (std::size_t i = 0; i < 4; ++i) {
            EXPECT_EQ(bits_of(sketch::butterworth_k<T>(8, i)), bits_of(four->rows()[i][1])) << "order 8, pair " << i;
        }
    }

    TYPED_TEST(nodes_in, two_pole_accepted_agrees_with_the_designer_s_bounds) {
        using T   = TypeParam;
        const T g = sketch::g_of(T(0.1));
        EXPECT_TRUE(sketch::two_pole_accepted(g, T(1)));
        EXPECT_TRUE(sketch::two_pole_accepted(g, T(0.01)));
        EXPECT_TRUE(sketch::two_pole_accepted(g, T(16)));
        EXPECT_FALSE(sketch::two_pole_accepted(g, T(0.009)));
        EXPECT_FALSE(sketch::two_pole_accepted(g, T(16.5)));
        EXPECT_FALSE(sketch::two_pole_accepted(g, T(-1)));
        EXPECT_FALSE(sketch::two_pole_accepted(T(0), T(1)));
        EXPECT_FALSE(sketch::two_pole_accepted(T(-0.1), T(1)));
        EXPECT_FALSE(sketch::two_pole_accepted(std::numeric_limits<T>::quiet_NaN(), T(1)));
        EXPECT_FALSE(sketch::two_pole_accepted(g, std::numeric_limits<T>::infinity()));
        EXPECT_TRUE(sketch::two_pole_accepted(sketch::g_of(catenae::svf_min_frequency<T>), T(1)));
        EXPECT_TRUE(sketch::two_pole_accepted(sketch::g_of(catenae::svf_max_frequency<T>), T(1)));
        EXPECT_FALSE(sketch::two_pole_accepted(sketch::g_of(catenae::svf_min_frequency<T>) / T(2), T(1)));
        EXPECT_FALSE(sketch::two_pole_accepted(sketch::g_of(catenae::svf_max_frequency<T>) * T(2), T(1)));
    }

    TYPED_TEST(nodes_in, g_fit_stands_this_far_from_the_tangent) {
        using T                = TypeParam;
        long double  worst_fit = 0.0L;
        long double  worst_of  = 0.0L;
        const double low       = static_cast<double>(catenae::svf_min_frequency<T>);
        const double high      = static_cast<double>(catenae::svf_max_frequency<T>);
        for (int i = 0; i <= 4000; ++i) {
            const T           f    = static_cast<T>(low * std::pow(high / low, i / 4000.0));
            const long double want = std::tan(k_pi * static_cast<long double>(f));
            worst_fit = std::fmax(worst_fit, std::fabs(static_cast<long double>(sketch::g_fit(f)) - want) / want);
            worst_of  = std::fmax(worst_of, std::fabs(static_cast<long double>(sketch::g_of(f)) - want) / want);
        }
        std::printf(
            "[ seam ] g against tan(pi f) in long double over 4,001 corners, %s: g_of within %.3e of it, g_fit within %.3e\n",
            name_of<T>(), plain(worst_of), plain(worst_fit));
        // Where long double is a double, the reference is the target's own tan, and no nearer than
        // it is: 4e-12 on newlib.
        EXPECT_LT(worst_of, sizeof(T) == 4 ? 1e-6L : (k_wide ? 1e-15L : 1e-10L));
        EXPECT_LT(worst_fit, sizeof(T) == 4 ? 1e-6L : (k_wide ? 1e-15L : 1e-10L));
        static_assert(sketch::g_fit(T(0.1)) > T(0.3249) && sketch::g_fit(T(0.1)) < T(0.3250), "the fit is a constant");
    }

    // --- A second-order section against catenae::svf ------------------------------------------

    /// One section of `response` at `f` and `q` through `catenae::svf`, and through the seam's
    /// tick with the node `pick` takes; every frame and both states compared.
    template <typename T, typename Pick>
    void against_svf(catenae::svf_response response, Pick&& pick, tally& frames, tally& states) {
        using stage_t      = catenae::svf<T, 1, 1>;
        std::uint32_t seed = 1;
        for (const double corner : k_corners) {
            for (const double sharp : k_qs) {
                const T f = static_cast<T>(corner);
                const T q = static_cast<T>(sharp);
                if (corner < static_cast<double>(catenae::svf_min_frequency<T>)) {
                    continue;
                }
                const auto design = catenae::svf_design<T, 1>::from_spec(
                    catenae::svf_spec<T>{}.with_response(response).with_frequency(f).with_q(q));
                ASSERT_TRUE(design.has_value());
                const stage_t           stage(*design);
                typename stage_t::state st{};
                catenae::no_workspace   ws{};
                stage.reset(st);
                const std::vector<T> x = signal<T>(++seed);
                std::vector<T>       y(x.size(), T{0});
                ASSERT_EQ(stage.run(st, ws, x, y), x.size());

                const T               g       = sketch::g_of(f);
                const T               k       = T{1} / q;
                const sketch::pair<T> derived = sketch::two_pole_derived(g, k);
                sketch::pair<T>       ic{};
                for (std::size_t i = 0; i < x.size(); ++i) {
                    const sketch::two_pole_nodes<T> nodes = sketch::two_pole_tick(g, k, derived, ic, x[i]);
                    frames.add(pick(k, x[i], nodes), y[i]);
                }
                states.add(ic[0], st.ic[0][0][0]);
                states.add(ic[1], st.ic[0][0][1]);
            }
        }
    }

    TYPED_TEST(nodes_in, each_node_is_svf_s_output_bit_for_bit) {
        using T     = TypeParam;
        using nodes = sketch::two_pole_nodes<T>;
        struct row {
            const char*           name;
            catenae::svf_response response;
            T (*pick)(T, T, const nodes&);
        };
        const std::array<row, 5> rows = {{
            {"low-pass", catenae::svf_response::lowpass, [](T, T, const nodes& n) { return n.low; }},
            {"high-pass", catenae::svf_response::highpass, [](T, T, const nodes& n) { return n.high; }},
            {"band-pass", catenae::svf_response::bandpass, [](T, T, const nodes& n) { return n.band; }},
            {"all-pass", catenae::svf_response::allpass,
             [](T k, T x, const nodes& n) { return sketch::two_pole_allpass(k, x, n); }},
            {"notch", catenae::svf_response::notch,
             [](T k, T x, const nodes& n) { return sketch::two_pole_notch(k, x, n); }},
        }};
        for (const row& r : rows) {
            tally frames;
            tally states;
            against_svf<T>(r.response, r.pick, frames, states);
            std::printf(
                "[ seam ] %-9s node against catenae::svf, %s: %lu frames, %lu the same bits, %lu zeros of the other sign, %lu other; %lu states, %lu the same bits\n",
                r.name, name_of<T>(), count(frames.same + frames.zero_sign + frames.differs), count(frames.same),
                count(frames.zero_sign), count(frames.differs), count(states.same + states.zero_sign + states.differs),
                count(states.same));
            EXPECT_EQ(frames.differs, 0u) << r.name;
            EXPECT_EQ(states.differs + states.zero_sign, 0u) << r.name;
        }
    }

    TYPED_TEST(nodes_in, the_all_pass_composed_from_the_nodes_is_not_the_kernel_s_bits) {
        using T = TypeParam;
        tally         composed;
        long double   furthest = 0.0L;
        std::uint32_t seed     = 100;
        for (const double corner : k_corners) {
            for (const double sharp : k_qs) {
                if (corner < static_cast<double>(catenae::svf_min_frequency<T>)) {
                    continue;
                }
                const T               g       = sketch::g_of(static_cast<T>(corner));
                const T               k       = T{1} / static_cast<T>(sharp);
                const sketch::pair<T> derived = sketch::two_pole_derived(g, k);
                sketch::pair<T>       ic{};
                for (const T x : signal<T>(++seed)) {
                    const sketch::two_pole_nodes<T> n      = sketch::two_pole_tick(g, k, derived, ic, x);
                    const T                         kernel = sketch::two_pole_allpass(k, x, n);
                    const T                         sum    = n.low - k * n.band + n.high;
                    composed.add(sum, kernel);
                    furthest = std::fmax(furthest,
                                         std::fabs(static_cast<long double>(sum) - static_cast<long double>(kernel)));
                }
            }
        }
        std::printf(
            "[ seam ] the all-pass as low - k band + high against x - 2 k band, %s: %lu frames, %lu the same bits, %lu other, furthest %.3e\n",
            name_of<T>(), count(composed.same + composed.zero_sign + composed.differs), count(composed.same),
            count(composed.differs), plain(furthest));
        // The composed form is the same response within the format's rounding, and not the same bits.
        EXPECT_GT(composed.differs, 0u);
        EXPECT_LT(furthest, sizeof(T) == 4 ? 1e-4L : 1e-12L);
    }

    TYPED_TEST(nodes_in, a_cascade_in_the_table_s_order_is_svf_of_two_and_four_sections) {
        using T        = TypeParam;
        const auto run = [](auto order_tag, auto sections_tag, catenae::svf_response response, tally& frames) {
            constexpr std::size_t order    = decltype(order_tag)::value;
            constexpr std::size_t sections = decltype(sections_tag)::value;
            using stage_t                  = catenae::svf<T, 1, sections>;
            for (const double corner : {0.004, 0.05, 0.1, 0.25, 0.4}) {
                const T    f      = static_cast<T>(corner);
                const auto design = catenae::svf_design<T, sections>::from_spec(
                    catenae::svf_spec<T>{}.with_response(response).with_frequency(f));
                ASSERT_TRUE(design.has_value());
                const stage_t           stage(*design);
                typename stage_t::state st{};
                catenae::no_workspace   ws{};
                stage.reset(st);
                const std::vector<T> x = signal<T>(7);
                std::vector<T>       y(x.size(), T{0});
                ASSERT_EQ(stage.run(st, ws, x, y), x.size());

                const T                               g = sketch::g_of(f);
                std::array<sketch::pair<T>, sections> derived{};
                std::array<sketch::pair<T>, sections> ic{};
                for (std::size_t s = 0; s < sections; ++s) {
                    derived[s] = sketch::two_pole_derived(g, sketch::butterworth_k<T>(order, s));
                }
                for (std::size_t i = 0; i < x.size(); ++i) {
                    T v = x[i];
                    for (std::size_t s = 0; s < sections; ++s) {
                        const auto n =
                            sketch::two_pole_tick(g, sketch::butterworth_k<T>(order, s), derived[s], ic[s], v);
                        v = response == catenae::svf_response::lowpass ? n.low : n.high;
                    }
                    frames.add(v, y[i]);
                }
            }
        };
        using two   = std::integral_constant<std::size_t, 2>;
        using four  = std::integral_constant<std::size_t, 4>;
        using eight = std::integral_constant<std::size_t, 8>;
        tally frames;
        run(four{}, two{}, catenae::svf_response::lowpass, frames);
        run(four{}, two{}, catenae::svf_response::highpass, frames);
        run(eight{}, four{}, catenae::svf_response::lowpass, frames);
        run(eight{}, four{}, catenae::svf_response::highpass, frames);
        std::printf(
            "[ seam ] Butterworth 4 and 8 from butterworth_k against svf of 2 and 4 sections, %s: %lu frames, %lu the same bits, %lu zeros of the other sign, %lu other\n",
            name_of<T>(), count(frames.same + frames.zero_sign + frames.differs), count(frames.same),
            count(frames.zero_sign), count(frames.differs));
        EXPECT_EQ(frames.differs, 0u);
    }

    // --- The first-order section against its closed form --------------------------------------

    TYPED_TEST(nodes_in, the_one_pole_is_the_bilinear_transform_of_one_over_s_plus_one) {
        using T                 = TypeParam;
        const long double bound = sizeof(T) == 4 ? 4e-6L : 4e-15L;
        long double       worst = 0.0L;
        for (const double corner : k_corners) {
            if (corner < static_cast<double>(catenae::svf_min_frequency<T>)) {
                continue;
            }
            const T g  = sketch::g_of(static_cast<T>(corner));
            const T gg = sketch::one_pole_derived(g);
            EXPECT_EQ(bits_of(gg), bits_of(g / (T{1} + g)));
            // Its impulse response: h[0] = G, h[n] = 2 G (1 - G) (1 - 2 G)^(n - 1), from
            // H(z) = G (1 + z^-1) / (1 - (1 - 2 G) z^-1); the high-pass is the impulse less it,
            // and the all-pass twice it less the impulse.
            const long double big  = static_cast<long double>(gg);
            const long double pole = 1.0L - 2.0L * big;
            T                 s    = T{0};
            long double       tail = 2.0L * big * (1.0L - big);
            for (std::size_t n = 0; n < 2000; ++n) {
                const T                         x     = n == 0 ? T{1} : T{0};
                const sketch::one_pole_nodes<T> nodes = sketch::one_pole_tick(gg, s, x);
                const long double               want  = n == 0 ? big : tail;
                if (n > 0) {
                    tail *= pole;
                }
                const long double unit = n == 0 ? 1.0L : 0.0L;
                worst                  = std::fmax(worst, std::fabs(static_cast<long double>(nodes.low) - want));
                EXPECT_TRUE(within(static_cast<long double>(nodes.low), want, bound)) << "low, frame " << n;
                EXPECT_TRUE(within(static_cast<long double>(nodes.high), unit - want, bound)) << "high, frame " << n;
                EXPECT_TRUE(within(static_cast<long double>(sketch::one_pole_allpass(nodes)), 2.0L * want - unit,
                                   2.0L * bound));
            }
        }
        std::printf(
            "[ seam ] one-pole impulse response against G, 2G(1-G)(1-2G)^(n-1), %s: 2,000 frames at each corner, furthest %.3e\n",
            name_of<T>(), plain(worst));
    }

    TYPED_TEST(nodes_in, the_one_pole_s_response_is_the_analog_one_at_the_warped_frequency) {
        using T = TypeParam;
        // At a frequency w the section is 1 / (1 + j tan(w / 2) / g): half power where
        // tan(w / 2) = g, the corner it was designed at; 1 at DC; the all-pass of magnitude 1.
        const long double bound = sizeof(T) == 4 ? 2e-5L : 1e-12L;
        for (const double corner : {0.004, 0.05, 0.1, 0.25, 0.4}) {
            const T        g  = sketch::g_of(static_cast<T>(corner));
            const T        gg = sketch::one_pole_derived(g);
            T              s  = T{0};
            std::vector<T> low;
            std::vector<T> all;
            for (std::size_t n = 0; n < 6000; ++n) {
                const auto nodes = sketch::one_pole_tick(gg, s, n == 0 ? T{1} : T{0});
                low.push_back(nodes.low);
                all.push_back(sketch::one_pole_allpass(nodes));
            }
            for (const double at : {0.0, corner / 3.0, corner, 0.5 * (corner + 0.5)}) {
                const long double         w = 2.0L * k_pi * static_cast<long double>(at);
                std::complex<long double> h_low(0.0L, 0.0L);
                std::complex<long double> h_all(0.0L, 0.0L);
                for (std::size_t n = 0; n < low.size(); ++n) {
                    const std::complex<long double> turn = std::polar(1.0L, -w * static_cast<long double>(n));
                    h_low += static_cast<long double>(low[n]) * turn;
                    h_all += static_cast<long double>(all[n]) * turn;
                }
                const std::complex<long double> want =
                    1.0L / std::complex<long double>(1.0L, std::tan(w / 2.0L) / static_cast<long double>(g));
                EXPECT_TRUE(within(std::abs(h_low - want), 0.0L, bound)) << "corner " << corner << " at " << at;
                EXPECT_TRUE(within(std::abs(h_all), 1.0L, bound)) << "corner " << corner << " at " << at;
            }
        }
    }

    TYPED_TEST(nodes_in, the_one_pole_s_two_nodes_sum_to_the_input_within_a_rounding) {
        using T = TypeParam;
        tally         sum;
        long double   furthest = 0.0L;
        std::uint32_t seed     = 300;
        for (const double corner : k_corners) {
            if (corner < static_cast<double>(catenae::svf_min_frequency<T>)) {
                continue;
            }
            const T gg = sketch::one_pole_derived(sketch::g_of(static_cast<T>(corner)));
            T       s  = T{0};
            for (const T x : signal<T>(++seed)) {
                const auto nodes = sketch::one_pole_tick(gg, s, x);
                const T    back  = nodes.low + nodes.high;
                sum.add(back, x);
                furthest = std::fmax(furthest, std::fabs(static_cast<long double>(back) - static_cast<long double>(x)));
            }
        }
        std::printf(
            "[ seam ] one-pole low + high against the input, %s: %lu frames, %lu the same bits, %lu zeros of the other sign, %lu other, furthest %.3e\n",
            name_of<T>(), count(sum.same + sum.zero_sign + sum.differs), count(sum.same), count(sum.zero_sign),
            count(sum.differs), plain(furthest));
        EXPECT_LT(furthest, sizeof(T) == 4 ? 2e-7L : 4e-16L);
    }

    // --- The order tables ----------------------------------------------------------------------

    TEST(nodes, the_butterworth_q_of_every_order_is_the_formula_s) {
        long double worst  = 0.0L;
        std::size_t values = 0;
        for (std::size_t order = 1; order <= sketch::max_order; ++order) {
            const std::size_t pairs = sketch::butterworth_pairs(order);
            EXPECT_EQ(pairs, order / 2);
            EXPECT_EQ(sketch::butterworth_has_real_pole(order), order % 2 == 1);
            for (std::size_t i = 0; i < pairs; ++i) {
                // Pair i, ascending in Q, is the j-th from the sharpest, 1 / (2 sin((2j + 1) pi / (2N))).
                const std::size_t j = pairs - 1 - i;
                const long double want =
                    1.0L
                    / (2.0L
                       * std::sin(static_cast<long double>(2 * j + 1) * k_pi / static_cast<long double>(2 * order)));
                const double      got  = sketch::butterworth_q<double>(order, i);
                const double      near = static_cast<double>(want);
                const long double unit =
                    static_cast<long double>(std::nextafter(near, 1e9)) - static_cast<long double>(near);
                const long double off = std::fabs(static_cast<long double>(got) - want) / unit;
                worst                 = std::fmax(worst, off);
                EXPECT_LE(off, k_wide ? 0.5005L : 2.0L) << "order " << order << ", pair " << i;
                EXPECT_EQ(sketch::butterworth_q<float>(order, i), static_cast<float>(got));
                EXPECT_EQ(sketch::butterworth_k<double>(order, i), 1.0 / got);
                EXPECT_EQ(sketch::butterworth_k<float>(order, i), 1.0f / static_cast<float>(got));
                if (i > 0) {
                    EXPECT_LT(sketch::butterworth_q<double>(order, i - 1), got) << "ascending";
                }
                ++values;
            }
        }
        std::printf(
            "[ seam ] Butterworth Qs of orders 1 to 16 against 1/(2 sin((2j+1) pi/(2N))): %lu values, worst %.4f of a double's last place\n",
            count(values), plain(worst));
        EXPECT_EQ(values, 64u);
    }

    /// The analog nodes of a section at s.
    struct analog {
        std::complex<long double> low;
        std::complex<long double> high;
        std::complex<long double> all;
    };

    template <typename T>
    analog nodes_at(const section<T>& sec, std::complex<long double> s) {
        if (sec.kind == section_kind::one_pole) {
            const std::complex<long double> d = s + 1.0L;
            return {1.0L / d, s / d, (1.0L - s) / d};
        }
        const long double               k = static_cast<long double>(sec.k);
        const std::complex<long double> d = s * s + k * s + 1.0L;
        return {1.0L / d, s * s / d, (s * s - k * s + 1.0L) / d};
    }

    TEST(nodes, every_order_s_sections_are_butterworth_s_magnitude) {
        long double worst = 0.0L;
        each_order([&worst](auto tag) {
            constexpr std::size_t order = decltype(tag)::value;
            const auto            list  = sketch::split_sections<double, order>();
            // An odd order's side is the Butterworth of that order: |L|^2 = 1 / (1 + w^(2N)). An even
            // order's is the Butterworth of half the order twice: |L| = 1 / (1 + w^N) (Linkwitz-Riley).
            for (const long double w : {0.1L, 0.5L, 0.8L, 1.0L, 1.25L, 2.0L, 10.0L}) {
                const std::complex<long double> s(0.0L, w);
                std::complex<long double>       low(1.0L, 0.0L);
                std::complex<long double>       high(1.0L, 0.0L);
                for (const auto& sec : list) {
                    const analog n = nodes_at(sec, s);
                    low *= n.low;
                    high *= n.high;
                }
                const long double to_n = std::pow(w, static_cast<long double>(order));
                const long double want_low =
                    order % 2 != 0 ? 1.0L / std::sqrt(1.0L + to_n * to_n) : 1.0L / (1.0L + to_n);
                const long double want_high = want_low * to_n;
                worst                       = std::fmax(worst, std::fabs(std::abs(low) - want_low) / want_low);
                worst                       = std::fmax(worst, std::fabs(std::abs(high) - want_high) / want_high);
                EXPECT_TRUE(within(std::abs(low) / want_low, 1.0L, 1e-13L))
                    << "order " << order << " at " << static_cast<double>(w);
                EXPECT_TRUE(within(std::abs(high) / want_high, 1.0L, 1e-13L))
                    << "order " << order << " at " << static_cast<double>(w);
            }
        });
        std::printf(
            "[ seam ] each order's low and high sides against Butterworth's and Linkwitz-Riley's magnitudes, orders 1 to 16 at 7 frequencies: furthest %.3e of the value\n",
            plain(worst));
    }

    TEST(nodes, every_order_s_two_sides_sum_to_its_all_pass) {
        long double worst = 0.0L;
        each_order([&worst](auto tag) {
            constexpr std::size_t order = decltype(tag)::value;
            const auto            side  = sketch::split_sections<double, order>();
            const auto            pass  = sketch::allpass_sections<double, order>();
            const long double     sign  = sketch::split_inverts_high(order) ? -1.0L : 1.0L;
            for (int i = -40; i <= 40; ++i) {
                const std::complex<long double> s(0.0L, std::pow(10.0L, static_cast<long double>(i) / 20.0L));
                std::complex<long double>       low(1.0L, 0.0L);
                std::complex<long double>       high(1.0L, 0.0L);
                std::complex<long double>       all(1.0L, 0.0L);
                for (const auto& sec : side) {
                    const analog n = nodes_at(sec, s);
                    low *= n.low;
                    high *= n.high;
                }
                for (const auto& sec : pass) {
                    all *= nodes_at(sec, s).all;
                }
                const std::complex<long double> sum = low + sign * high;
                worst                               = std::fmax(worst, std::abs(sum - all));
                EXPECT_TRUE(within(std::abs(sum - all), 0.0L, 2e-13L))
                    << "order " << order << " at " << static_cast<double>(s.imag());
                EXPECT_TRUE(within(std::abs(sum), 1.0L, 2e-13L)) << "order " << order;
            }
        });
        std::printf(
            "[ seam ] low + high (the high inverted at 2, 6, 10, 14) against the all-pass list, orders 1 to 16 at 81 frequencies: furthest %.3e\n",
            plain(worst));
    }

    TEST(nodes, the_lists_have_the_counts_the_orders_ask) {
        // One side: an odd order's (N - 1) / 2 pairs and a one-pole; an even order's half, twice.
        const std::array<std::size_t, 16> side = {1, 2, 2, 2, 3, 4, 4, 4, 5, 6, 6, 6, 7, 8, 8, 8};
        // The all-pass: an odd order's (N + 1) / 4 pairs; an even order's half, once.
        const std::array<std::size_t, 16> pass     = {0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4};
        const std::array<bool, 16>        inverted = {false, true, false, false, false, true, false, false,
                                                      false, true, false, false, false, true, false, false};
        each_order([&](auto tag) {
            constexpr std::size_t order = decltype(tag)::value;
            EXPECT_EQ(sketch::split_section_count(order), side[order - 1]) << order;
            EXPECT_EQ(sketch::allpass_section_count(order), pass[order - 1]) << order;
            EXPECT_EQ(sketch::split_inverts_high(order), inverted[order - 1]) << order;
            EXPECT_EQ(sketch::split_prototype(order) * sketch::split_passes(order), order);
            const auto  list  = sketch::split_sections<float, order>();
            std::size_t poles = 0;
            for (const auto& sec : list) {
                poles += sketch::section_memory(sec.kind);
                if (sec.kind == section_kind::two_pole) {
                    EXPECT_TRUE(sketch::two_pole_accepted(0.3f, sec.k)) << "order " << order;
                }
            }
            // A side has as many poles as the split's order, and as many values of memory a channel.
            EXPECT_EQ(poles, order);
            // An odd pass opens with its one-pole.
            if (sketch::butterworth_has_real_pole(sketch::split_prototype(order))) {
                EXPECT_EQ(list[0].kind, section_kind::one_pole);
            }
            // No all-pass has a first-order section unless the order is even and its half odd.
            for (const auto& sec : sketch::allpass_sections<float, order>()) {
                if (sec.kind == section_kind::one_pole) {
                    EXPECT_TRUE(order % 2 == 0 && (order / 2) % 2 == 1);
                }
            }
        });
    }

    /// One side's node of each section, over a list, the states in `memory`.
    template <typename T, std::size_t Count>
    struct cascade {
        std::array<section<T>, Count>      list{};
        std::array<sketch::pair<T>, Count> derived{};
        std::array<sketch::pair<T>, Count> ic{};
        T                                  g{};
        T                                  big{};

        cascade(const std::array<section<T>, Count>& sections, T corner_g)
        : list(sections)
        , g(corner_g)
        , big(sketch::one_pole_derived(corner_g)) {
            for (std::size_t s = 0; s < Count; ++s) {
                derived[s] = sketch::two_pole_derived(g, list[s].k);
            }
        }

        /// 0 the low node of each section, 1 the high, 2 the all-pass.
        T tick(int which, T x) {
            for (std::size_t s = 0; s < Count; ++s) {
                if (list[s].kind == section_kind::one_pole) {
                    const auto n = sketch::one_pole_tick(big, ic[s][0], x);
                    x            = which == 0 ? n.low : (which == 1 ? n.high : sketch::one_pole_allpass(n));
                }
                else {
                    const T    in = x;
                    const auto n  = sketch::two_pole_tick(g, list[s].k, derived[s], ic[s], in);
                    x = which == 0 ? n.low : (which == 1 ? n.high : sketch::two_pole_allpass(list[s].k, in, n));
                }
            }
            return x;
        }
    };

    TYPED_TEST(nodes_in, through_the_ticks_every_order_s_two_sides_sum_to_its_all_pass) {
        using T                           = TypeParam;
        long double                 worst = 0.0L;
        std::array<long double, 16> by_order{};
        each_order([&](auto tag) {
            constexpr std::size_t order = decltype(tag)::value;
            const T               sign  = sketch::split_inverts_high(order) ? T{-1} : T{1};
            for (const double corner : {0.004, 1.0 / 48.0, 0.1, 0.25, 0.4}) {
                const T                                          g = sketch::g_of(static_cast<T>(corner));
                cascade<T, sketch::split_section_count(order)>   low(sketch::split_sections<T, order>(), g);
                cascade<T, sketch::split_section_count(order)>   high(sketch::split_sections<T, order>(), g);
                cascade<T, sketch::allpass_section_count(order)> pass(sketch::allpass_sections<T, order>(), g);
                for (const T x : signal<T>(static_cast<std::uint32_t>(order))) {
                    const T           sum  = low.tick(0, x) + sign * high.tick(1, x);
                    const T           want = pass.tick(2, x);
                    const long double off  = std::fabs(static_cast<long double>(sum) - static_cast<long double>(want));
                    by_order[order - 1]    = std::fmax(by_order[order - 1], off);
                }
            }
            worst = std::fmax(worst, by_order[order - 1]);
        });
        std::printf(
            "[ seam ] through the ticks, low + high against the all-pass list, %s, 5 corners, 4,096 frames each, the furthest by order 1 to 16:\n[ seam ]  ",
            name_of<T>());
        for (const long double off : by_order) {
            std::printf(" %.1e", plain(off));
        }
        std::printf("\n");
        // The input is within half of full scale; a split of order 16 at a low corner in float is
        // the furthest, its sections' roundings summed.
        EXPECT_LT(worst, sizeof(T) == 4 ? 1e-3L : 1e-11L);
    }

} // namespace
