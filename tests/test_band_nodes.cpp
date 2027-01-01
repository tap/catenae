/// @file test_band_nodes.cpp
/// @brief The sections a split and a band are made of (include/catenae/detail/band_nodes.h): a
/// section's nodes against `svf` of that response, in Q4.27's memory against a model of 128 bits,
/// the first-order section against its closed form, and each order's lists against the Butterworth
/// and Linkwitz-Riley responses.
//
// Copyright 2026 Timothy Place

#include <algorithm>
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

#include "catenae/detail/band_nodes.h"
#include "catenae/detail/svf_kernel.h"
#include "catenae/stage.h"
#include "catenae/svf.h"
#include "catenae/svf_design.h"
#include "catenae_test/harness.h"
#include "crossover_fixed_support.h"

namespace {

    using catenae::svf_response;
    using catenae::detail::section_kind;
    using catenae::detail::split_section;
    using catenae::detail::svf_pair;
    using catenae::detail::two_pole_nodes;
    using cplx = std::complex<double>;

    constexpr double pi = 3.14159265358979323846;

    template <typename T>
    class band_nodes_formats : public ::testing::Test {};

    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(band_nodes_formats, formats, );

    template <typename T>
    constexpr bool is_float = std::is_same<T, float>::value;

    template <typename T>
    constexpr const char* name_of = is_float<T> ? "float" : "double";

    template <typename A>
    bool same_bits(const A& a, const A& b) {
        return std::memcmp(&a, &b, sizeof(A)) == 0;
    }

    /// Whether two values are one value, a zero of either sign the same: an exact comparison, and meant.
    template <typename T>
    bool same_value(T a, T b) {
        return a <= b && a >= b;
    }

    /// A count as newlib's printf takes it, which reads no %zu.
    unsigned long count_of(std::size_t n) {
        return static_cast<unsigned long>(n);
    }

    /// 4,096 frames: 3,000 of noise within half of full scale, silence, an impulse of each sign and a
    /// -0 behind the second, and silence to the end, so that zeros of both signs pass through.
    template <typename T>
    std::vector<T> programme(std::uint32_t seed) {
        catenae_test::signal s(seed);
        std::vector<T>       x(4096, T{0});
        std::generate_n(x.begin(), 3000, [&s] { return static_cast<T>(0.5) * s.next<T>(); });
        x[3400] = T{1};
        x[3700] = T{-1};
        x[3701] = -T{0};
        return x;
    }

    /// Calls f with each order from 1 to 16 as a constant.
    template <typename F, std::size_t... I>
    void each_order(const F& f, std::index_sequence<I...> /*orders*/) {
        (f(std::integral_constant<std::size_t, I + 1>{}), ...);
    }

    template <typename F>
    void each_order(const F& f) {
        each_order(f, std::make_index_sequence<catenae::detail::k_butterworth_orders>{});
    }

    constexpr std::array<double, 12> corners = {0.0002, 0.001, 0.004, 1.0 / 48.0, 0.05, 0.1,
                                                0.2,    0.25,  0.3,   0.4,        0.45, 0.49};
    constexpr std::array<double, 6>  qs      = {0.5, 0.7071067811865476, 1.0, 2.0, 5.0, 20.0};

    /// `x` through `svf` of the design `d`, its state left in `st`.
    template <typename T, std::size_t Sections>
    std::vector<T> through_svf(const catenae::svf_design<T, Sections>& d, const std::vector<T>& x,
                               typename catenae::svf<T, 1, Sections>::state& st) {
        const catenae::svf<T, 1, Sections> stage(d);
        catenae::no_workspace              ws{};
        std::vector<T>                     y(x.size());
        stage.reset(st);
        EXPECT_EQ(stage.run(st, ws, x, y), x.size());
        return y;
    }

    /// The tangent of a corner in cycles per sample, as `svf`'s designer makes it.
    template <typename T>
    T tangent_of(double corner) {
        const auto d = catenae::svf_design<T, 1>::from_spec(
            catenae::svf_spec<T>{}.with_response(svf_response::lowpass).with_frequency(static_cast<T>(corner)));
        EXPECT_TRUE(d.has_value()) << corner;
        return d.has_value() ? d->rows()[0][0] : T{0};
    }

    /// The node of a section a side or an all-pass takes.
    enum class node : std::uint8_t { low, high, allpass };

    /// The one of three that `takes` names.
    template <typename V>
    V taken(node takes, V low, V high, V allpass) {
        return takes == node::low ? low : (takes == node::high ? high : allpass);
    }

    /// A list's sections run in order at one corner, each giving one node.
    template <typename T, std::size_t Count>
    struct cascade {
        std::array<split_section<T>, Count> list;
        T                                   g;
        node                                takes;
        std::array<svf_pair<T>, Count>      ic{};

        T tick(T x) {
            for (std::size_t s = 0; s < Count; ++s) {
                const T k = list[s].k;
                if (list[s].kind == section_kind::one_pole) {
                    const auto n = catenae::detail::one_pole_tick(catenae::detail::one_pole_derived(g), ic[s][0], x);
                    x            = taken(takes, n.low, n.high, catenae::detail::one_pole_allpass(n));
                }
                else {
                    const auto n = catenae::detail::two_pole_tick(g, k, catenae::detail::svf_derived(g, k), ic[s], x);
                    x            = taken(takes, n.low, n.high, catenae::detail::two_pole_allpass(k, x, n));
                }
            }
            return x;
        }
    };

    /// A section's response at s in the analogue prototype, whose corner is 1.
    template <typename T>
    cplx prototype_of(const split_section<T>& section, node takes, cplx s) {
        if (section.kind == section_kind::one_pole) {
            return taken(takes, cplx(1.0), s, 1.0 - s) / (s + 1.0);
        }
        const double k = static_cast<double>(section.k);
        return taken(takes, cplx(1.0), s * s, s * s - k * s + 1.0) / (s * s + k * s + 1.0);
    }

    template <typename T, std::size_t Count>
    cplx prototype_of(const std::array<split_section<T>, Count>& list, node takes, cplx s) {
        cplx h(1.0);
        for (const split_section<T>& section : list) {
            h *= prototype_of(section, takes, s);
        }
        return h;
    }

    /// The magnitude of a side of a split of `order` at w times its corner: Butterworth's of an odd
    /// order, 1 / sqrt(1 + w^(2N)), and its square at half the order for an even one, 1 / (1 + w^N); the
    /// high side's is w^N times it.
    double side_magnitude(std::size_t order, double w, bool high) {
        const double to_n = std::pow(w, static_cast<double>(order));
        const double low  = order % 2 != 0 ? 1.0 / std::sqrt(1.0 + to_n * to_n) : 1.0 / (1.0 + to_n);
        return high ? to_n * low : low;
    }

    // A frame, a design's words and a list are constant expressions.
    constexpr float ticked = [] {
        svf_pair<float> ic{};
        return catenae::detail::two_pole_tick(0.25f, 1.25f, catenae::detail::svf_derived(0.25f, 1.25f), ic, 1.0f).low;
    }();
    static_assert(ticked > 0.0f, "a frame is a constant expression");
    static_assert(catenae::detail::split_sections<float, 4>()[1].k > 1.41f, "a list is a constant expression");
    static_assert(catenae::detail::allpass_sections<double, 1>().empty(), "the sides of order 1 sum to their input");

    /// One section of the response the node `pick` is, at every corner and Q, beside `svf` of it.
    template <typename T, typename Pick>
    void expect_svf_in_value(svf_response response, const char* name, const Pick& pick) {
        std::uint32_t seed   = 1;
        std::size_t   frames = 0;
        std::size_t   signs  = 0;
        for (const double corner : corners) {
            for (const double q : qs) {
                const auto d = catenae::svf_design<T, 1>::from_spec(catenae::svf_spec<T>{}
                                                                        .with_response(response)
                                                                        .with_frequency(static_cast<T>(corner))
                                                                        .with_q(static_cast<T>(q)));
                ASSERT_TRUE(d.has_value()) << name << " at " << corner;
                const std::vector<T>                  x = programme<T>(++seed);
                typename catenae::svf<T, 1, 1>::state st{};
                const std::vector<T>                  y = through_svf<T, 1>(*d, x, st);
                const T                               g = d->rows()[0][0];
                const T                               k = d->rows()[0][1];
                svf_pair<T>                           ic{};
                std::size_t                           apart = 0;
                for (std::size_t i = 0; i < x.size(); ++i) {
                    const T v = pick(k, x[i], catenae::detail::two_pole_tick(g, k, d->derived()[0], ic, x[i]));
                    apart += same_value(v, y[i]) ? 0u : 1u;
                    signs += same_bits(v, y[i]) ? 0u : 1u;
                }
                frames += x.size();
                EXPECT_EQ(apart, 0u) << name << " at " << corner << ", Q " << q;
                EXPECT_TRUE(same_bits(ic, st.ic[0][0])) << name << " at " << corner << ", Q " << q;
            }
        }
        std::printf("[ band_nodes ] %s, %s: %lu frames in value svf's, %lu of them a zero of the other sign\n", name,
                    name_of<T>, count_of(frames), count_of(signs));
    }

    // Each node of a frame is what svf of that response gives, over twelve corners, six Qs and an input
    // that passes zeros of both signs; the states are svf's bits.
    //
    // @relation(CAT-BAND-NODES-001, scope=function)
    TYPED_TEST(band_nodes_formats, ANodeIsSvfsOutputInValue) {
        using sample = TypeParam;
        using nodes  = two_pole_nodes<sample>;
        expect_svf_in_value<sample>(svf_response::lowpass, "low", [](sample, sample, const nodes& n) { return n.low; });
        expect_svf_in_value<sample>(svf_response::bandpass, "band",
                                    [](sample, sample, const nodes& n) { return n.band; });
        expect_svf_in_value<sample>(svf_response::highpass, "high",
                                    [](sample, sample, const nodes& n) { return n.high; });
        expect_svf_in_value<sample>(svf_response::allpass, "all-pass", [](sample k, sample x, const nodes& n) {
            return catenae::detail::two_pole_allpass(k, x, n);
        });
        expect_svf_in_value<sample>(svf_response::notch, "notch", [](sample k, sample x, const nodes& n) {
            return catenae::detail::two_pole_notch(k, x, n);
        });
    }

    // The first-order section's impulse response is G, then 2 G (1 - G) (1 - 2 G)^(n - 1), the bilinear
    // transform of 1 / (s + 1); its high node is the impulse less it, its all-pass the one less the other.
    //
    // @relation(CAT-BAND-NODES-002, scope=function)
    TYPED_TEST(band_nodes_formats, TheFirstOrderSectionIsItsClosedForm) {
        using sample       = TypeParam;
        const double bound = is_float<sample> ? 1.2e-7 : 4e-16;
        double       worst = 0.0;
        for (const double corner : corners) {
            const sample derived = catenae::detail::one_pole_derived(tangent_of<sample>(corner));
            const double big     = static_cast<double>(derived);
            double       tail    = 2.0 * big * (1.0 - big);
            sample       s       = sample{0};
            for (std::size_t n = 0; n < 2000; ++n) {
                const auto   nodes = catenae::detail::one_pole_tick(derived, s, n == 0 ? sample{1} : sample{0});
                const double unit  = n == 0 ? 1.0 : 0.0;
                const double low   = n == 0 ? big : tail;
                tail *= n == 0 ? 1.0 : 1.0 - 2.0 * big;
                worst = std::fmax(worst, std::fabs(static_cast<double>(nodes.low) - low));
                worst = std::fmax(worst, std::fabs(static_cast<double>(nodes.high) - (unit - low)));
                worst = std::fmax(worst, 0.5
                                             * std::fabs(static_cast<double>(catenae::detail::one_pole_allpass(nodes))
                                                         - (2.0 * low - unit)));
            }
        }
        std::printf("[ band_nodes ] first order against its closed form, %s: within %.3g\n", name_of<sample>, worst);
        EXPECT_LE(worst, bound);
    }

    // The first-order section's two nodes sum to an input within full scale within half of the format's
    // epsilon, the roundings of the high node and of the sum, and not to its bits.
    //
    // @relation(CAT-BAND-NODES-003, scope=function)
    TYPED_TEST(band_nodes_formats, TheFirstOrderNodesSumToTheInputWithinTwoRoundings) {
        using sample         = TypeParam;
        std::uint32_t seed   = 300;
        std::size_t   frames = 0;
        std::size_t   apart  = 0;
        double        worst  = 0.0;
        for (const double corner : corners) {
            const sample derived = catenae::detail::one_pole_derived(tangent_of<sample>(corner));
            sample       s       = sample{0};
            for (const sample x : programme<sample>(++seed)) {
                const auto   nodes = catenae::detail::one_pole_tick(derived, s, x);
                const sample sum   = nodes.low + nodes.high;
                apart += same_value(sum, x) ? 0u : 1u;
                worst = std::fmax(worst, std::fabs(static_cast<double>(sum) - static_cast<double>(x)));
                ++frames;
            }
        }
        std::printf("[ band_nodes ] first order, low + high against the input, %s: %lu of %lu frames apart, by %.3g\n",
                    name_of<sample>, count_of(apart), count_of(frames), worst);
        EXPECT_GT(apart, 0u);
        EXPECT_LE(worst, 0.5 * static_cast<double>(std::numeric_limits<sample>::epsilon()));
    }

    // The table's Qs are Butterworth's formula, each the double nearest it and each order's ascending; k
    // is 1/Q in the format.
    //
    // @relation(CAT-BAND-NODES-004, scope=function)
    TEST(band_nodes, TheQsOfEveryOrderAreButterworths) {
        constexpr bool        wide    = std::numeric_limits<long double>::digits > std::numeric_limits<double>::digits;
        constexpr long double turn    = 3.141592653589793238462643383279502884L;
        std::size_t           qs_read = 0;
        for (std::size_t order = 1; order <= catenae::detail::k_butterworth_orders; ++order) {
            for (std::size_t i = 0; i < order / 2; ++i) {
                const std::size_t j = order / 2 - 1 - i;
                const long double angle =
                    static_cast<long double>(2 * j + 1) * turn / static_cast<long double>(2 * order);
                const long double want  = 1.0L / (2.0L * std::sin(angle));
                const double      q     = catenae::detail::butterworth_q<double>(order, i);
                const double      place = std::nextafter(q, 10.0) - q;
                // Where long double is double the reference itself is off by its sine's roundings.
                EXPECT_LE(std::fabs(static_cast<long double>(q) - want),
                          (wide ? 0.501L : 2.0L) * static_cast<long double>(place))
                    << "order " << order << ", pair " << i;
                EXPECT_TRUE(same_bits(catenae::detail::butterworth_q<float>(order, i), static_cast<float>(q)));
                EXPECT_TRUE(same_bits(catenae::detail::butterworth_k<double>(order, i), 1.0 / q));
                EXPECT_TRUE(same_bits(catenae::detail::butterworth_k<float>(order, i), 1.0f / static_cast<float>(q)));
                if (i > 0) {
                    EXPECT_LT(catenae::detail::butterworth_q<double>(order, i - 1), q) << "order " << order;
                }
                ++qs_read;
            }
        }
        EXPECT_EQ(qs_read, 64u);
    }

    /// The low or the high nodes of the Butterworth of order 2 Sections in series, beside `svf`'s two
    /// or four sections.
    template <typename T, std::size_t Sections>
    void expect_svf_cascade(svf_response response, node takes) {
        std::array<split_section<T>, Sections> list{};
        for (std::size_t s = 0; s < Sections; ++s) {
            list[s] = {section_kind::two_pole, catenae::detail::butterworth_k<T>(2 * Sections, s)};
        }
        for (const double corner : {0.004, 0.05, 0.1, 0.25, 0.4}) {
            const auto d = catenae::svf_design<T, Sections>::from_spec(
                catenae::svf_spec<T>{}.with_response(response).with_frequency(static_cast<T>(corner)));
            ASSERT_TRUE(d.has_value()) << corner;
            for (std::size_t s = 0; s < Sections; ++s) {
                EXPECT_TRUE(same_bits(list[s].k, d->rows()[s][1])) << "section " << s;
            }
            const std::vector<T>                         x = programme<T>(7);
            typename catenae::svf<T, 1, Sections>::state st{};
            const std::vector<T>                         y = through_svf<T, Sections>(*d, x, st);
            cascade<T, Sections>                         nodes{list, d->rows()[0][0], takes, {}};
            std::size_t                                  apart = 0;
            for (std::size_t i = 0; i < x.size(); ++i) {
                apart += same_value(nodes.tick(x[i]), y[i]) ? 0u : 1u;
            }
            EXPECT_EQ(apart, 0u) << Sections << " sections at " << corner;
        }
    }

    // The k of orders 4, 6 and 8 are the words svf's designer gives two to four sections, and sections of
    // them in the table's order are svf of that many, low and high.
    //
    // @relation(CAT-BAND-NODES-004, scope=function)
    TYPED_TEST(band_nodes_formats, ACascadeInTheTablesOrderIsSvfOfTwoToFourSections) {
        using sample = TypeParam;
        expect_svf_cascade<sample, 2>(svf_response::lowpass, node::low);
        expect_svf_cascade<sample, 2>(svf_response::highpass, node::high);
        expect_svf_cascade<sample, 3>(svf_response::lowpass, node::low);
        expect_svf_cascade<sample, 3>(svf_response::highpass, node::high);
        expect_svf_cascade<sample, 4>(svf_response::lowpass, node::low);
        expect_svf_cascade<sample, 4>(svf_response::highpass, node::high);
    }

    // The order each list's sections run in: a side of an odd order opens with its first-order section and
    // one of 2, 6, 10 or 14 with a section of Q 1/2, then the pairs, the sharpest last, once or twice; the
    // all-pass of an even order opens with a first-order section where half the order is odd.
    //
    // @relation(CAT-BAND-NODES-005, scope=function)
    TEST(band_nodes, TheListsNameEachOrdersSectionsInTheOrderTheyRun) {
        // Real poles counted one by one, as the family's table counts them; where a side has two, they
        // are one section.
        constexpr std::array<std::size_t, 16> side = {1, 2, 2, 2, 3, 4, 4, 4, 5, 6, 6, 6, 7, 8, 8, 8};
        constexpr std::array<std::size_t, 16> pass = {0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4};
        each_order([&](auto tag) {
            constexpr std::size_t order     = decltype(tag)::value;
            constexpr bool        two_real  = order == 2 || order == 6 || order == 10 || order == 14;
            constexpr std::size_t prototype = order % 2 != 0 ? order : order / 2;
            constexpr std::size_t pairs     = prototype > 1 ? prototype / 2 : 1; // no list of order 1 reads it
            const auto            list      = catenae::detail::split_sections<double, order>();
            const auto            all       = catenae::detail::allpass_sections<double, order>();
            EXPECT_EQ(catenae::detail::split_inverts_high(order), two_real) << order;
            EXPECT_EQ(list.size() + (two_real ? 1u : 0u), side[order - 1]) << order;
            EXPECT_EQ(all.size(), pass[order - 1]) << order;

            std::size_t memory = 0;
            for (const auto& section : list) {
                memory += catenae::detail::section_memory(section.kind);
            }
            EXPECT_EQ(memory, order) << "a side has a value of memory a channel for each pole";

            const std::size_t opens = prototype % 2;
            if (order % 2 != 0) {
                EXPECT_EQ(list[0].kind, section_kind::one_pole) << order;
            }
            else if (two_real) {
                EXPECT_EQ(list[0].kind, section_kind::two_pole) << order;
                EXPECT_TRUE(same_bits(list[0].k, 2.0)) << order;
            }
            for (std::size_t s = opens; s < list.size(); ++s) {
                const std::size_t pair = (s - opens) % pairs;
                EXPECT_EQ(list[s].kind, section_kind::two_pole) << order;
                EXPECT_TRUE(same_bits(list[s].k, catenae::detail::butterworth_k<double>(prototype, pair)))
                    << "order " << order << ", section " << s;
            }
            for (std::size_t s = 0; s < all.size(); ++s) {
                EXPECT_EQ(all[s].kind == section_kind::one_pole, two_real && s == 0) << order;
                if (s > 0 && all[s - 1].kind == section_kind::two_pole) {
                    EXPECT_LT(all[s].k, all[s - 1].k) << "the sharpest last, order " << order;
                }
            }
        });
    }

    // Each order's lists in the analogue prototype: a side's magnitude is Butterworth's or
    // Linkwitz-Riley's closed form, and the sides, the high one inverted where the order asks, sum to the
    // all-pass list's response, whose magnitude is 1.
    //
    // @relation(CAT-BAND-NODES-006, scope=function)
    TEST(band_nodes, EveryOrdersSidesAreTheClosedFormAndSumToItsAllPass) {
        double side = 0.0;
        double sum  = 0.0;
        each_order([&](auto tag) {
            constexpr std::size_t order = decltype(tag)::value;
            const auto            list  = catenae::detail::split_sections<double, order>();
            const auto            all   = catenae::detail::allpass_sections<double, order>();
            const double          sign  = catenae::detail::split_inverts_high(order) ? -1.0 : 1.0;
            for (int i = -40; i <= 40; ++i) {
                const double w    = std::pow(10.0, static_cast<double>(i) / 20.0);
                const cplx   s    = cplx(0.0, w);
                const cplx   low  = prototype_of(list, node::low, s);
                const cplx   high = prototype_of(list, node::high, s);
                side              = std::fmax(side, std::fabs(std::abs(low) / side_magnitude(order, w, false) - 1.0));
                side              = std::fmax(side, std::fabs(std::abs(high) / side_magnitude(order, w, true) - 1.0));
                sum               = std::fmax(sum, std::abs(low + sign * high - prototype_of(all, node::allpass, s)));
                sum               = std::fmax(sum, std::fabs(std::abs(low + sign * high) - 1.0));
            }
        });
        std::printf("[ band_nodes ] orders 1 to 16, 81 frequencies: a side within %.3g of its closed form, the "
                    "sum within %.3g of the all-pass\n",
                    side, sum);
        EXPECT_LE(side, 2e-13);
        EXPECT_LE(sum, 2e-13);
    }

    /// The response of an impulse response at `f` cycles per sample.
    template <typename T>
    cplx response_at(const std::vector<T>& h, double f) {
        const cplx step = std::polar(1.0, -2.0 * pi * f);
        cplx       turn(1.0);
        cplx       sum(0.0);
        for (const T x : h) {
            sum += static_cast<double>(x) * turn;
            turn *= step;
        }
        return sum;
    }

    // The same through the sections a stage runs: at a corner of 0.1 cycles per sample, a side's
    // response at f is its order's closed form at tan(pi f) over the corner's tangent.
    //
    // @relation(CAT-BAND-NODES-006, scope=function)
    TYPED_TEST(band_nodes_formats, ASideRunIsItsOrdersClosedFormAtTheWarpedFrequency) {
        using sample       = TypeParam;
        const sample g     = tangent_of<sample>(0.1);
        const double bound = is_float<sample> ? 4e-6 : 1e-13;
        double       worst = 0.0;
        each_order([&](auto tag) {
            constexpr std::size_t order = decltype(tag)::value;
            const auto            list  = catenae::detail::split_sections<sample, order>();
            for (const bool high : {false, true}) {
                cascade<sample, list.size()> side{list, g, high ? node::high : node::low, {}};
                std::vector<sample>          h(1024);
                for (std::size_t n = 0; n < h.size(); ++n) {
                    h[n] = side.tick(n == 0 ? sample{1} : sample{0});
                }
                for (const double f : {0.01, 0.06, 0.1, 0.14, 0.3, 0.45}) {
                    const double w    = std::tan(pi * f) / static_cast<double>(g);
                    const double want = side_magnitude(order, w, high);
                    const double off  = std::fabs(std::abs(response_at(h, f)) - want);
                    worst             = std::fmax(worst, off);
                    EXPECT_LE(off, bound) << "order " << order << (high ? " high" : " low") << " at " << f;
                }
            }
        });
        std::printf("[ band_nodes ] a side run, orders 1 to 16, %s: within %.3g of its closed form\n", name_of<sample>,
                    worst);
    }

    /// How far low plus high through the sections a stage runs stands from the all-pass list run, over
    /// an input: the largest difference.
    template <typename T, std::size_t Order>
    double sum_apart(double corner, const std::vector<T>& x) {
        constexpr auto          list = catenae::detail::split_sections<T, Order>();
        constexpr auto          all  = catenae::detail::allpass_sections<T, Order>();
        const T                 sign = catenae::detail::split_inverts_high(Order) ? T{-1} : T{1};
        const T                 g    = tangent_of<T>(corner);
        cascade<T, list.size()> low{list, g, node::low, {}};
        cascade<T, list.size()> high{list, g, node::high, {}};
        cascade<T, all.size()>  pass{all, g, node::allpass, {}};
        double                  off = 0.0;
        for (const T v : x) {
            const T sum = low.tick(v) + sign * high.tick(v);
            off         = std::fmax(off, std::fabs(static_cast<double>(sum) - static_cast<double>(pass.tick(v))));
        }
        return off;
    }

    /// A full-scale square at a corner, 8,192 frames.
    template <typename T>
    std::vector<T> square_at(double corner) {
        std::vector<T> x(8192);
        for (std::size_t n = 0; n < x.size(); ++n) {
            x[n] = std::fmod(static_cast<double>(n) * corner, 1.0) < 0.5 ? T{1} : T{-1};
        }
        return x;
    }

    // Low plus high through the sections a stage runs is the all-pass list run as far as each run's
    // rounding goes, which grows as the corner falls and with the input: over noise within half of full
    // scale, and over a full-scale square at each corner.
    //
    // @relation(CAT-BAND-NODES-007, scope=function)
    TYPED_TEST(band_nodes_formats, TheTwoSidesRunSumToTheAllPassRunWithinTheirRounding) {
        using sample                          = TypeParam;
        constexpr std::array<double, 6> falls = {0.4, 0.25, 0.1, 1.0 / 48.0, 0.004, 0.0005};
        // The largest at each corner over a full-scale square, orders 1 to 16, a half above what was
        // measured, since a target's own tangent moves the last bit of a corner's word.
        constexpr std::array<double, 6> bound =
            is_float<sample> ? std::array<double, 6>{6e-6, 2.5e-6, 3e-6, 1.5e-5, 4.7e-5, 1.9e-4}
                             : std::array<double, 6>{7e-15, 7e-15, 8e-15, 2e-14, 1.05e-13, 5.7e-13};
        double                noise = 0.0;
        std::array<double, 6> square{};
        for (std::size_t c = 0; c < falls.size(); ++c) {
            const std::vector<sample> loud = square_at<sample>(falls[c]);
            each_order([&](auto tag) {
                constexpr std::size_t order = decltype(tag)::value;
                square[c]                   = std::fmax(square[c], sum_apart<sample, order>(falls[c], loud));
                if (c + 1 < falls.size()) {
                    const std::vector<sample> x = programme<sample>(static_cast<std::uint32_t>(order));
                    noise                       = std::fmax(noise, sum_apart<sample, order>(falls[c], x));
                }
            });
            std::printf("[ limit ] band_nodes: low + high run against the all-pass run in %s, orders 1 to 16, a "
                        "full-scale square at %.4g: within %.3g\n",
                        name_of<sample>, falls[c], square[c]);
            EXPECT_LE(square[c], bound[c]) << falls[c];
            EXPECT_GT(square[c], 0.0) << "not the same bits";
        }
        std::printf("[ limit ] band_nodes: the same over noise within half of full scale, corners 0.004 to 0.4, %s: "
                    "within %.3g\n",
                    name_of<sample>, noise);
        EXPECT_LE(noise, is_float<sample> ? 1e-6 : 2.5e-15);
        EXPECT_GT(square[5], 50.0 * square[2]) << "more as the corner falls";
    }

    // A section's nodes for an input that is not finite, or that overflows a section: the low node of an
    // infinite input is an infinity where `svf` gives a NaN, since `svf` multiplies the other two nodes by
    // zero mixes.
    //
    // @relation(CAT-BAND-NODES-008, scope=function)
    TYPED_TEST(band_nodes_formats, AnInfiniteNodeIsWhereSvfGivesANaN) {
        using sample = TypeParam;
        const auto d = catenae::svf_design<sample, 1>::from_spec(
            catenae::svf_spec<sample>{}.with_response(svf_response::lowpass).with_frequency(static_cast<sample>(0.1)));
        ASSERT_TRUE(d.has_value());
        const std::vector<sample>                  x = {sample{1}, std::numeric_limits<sample>::infinity()};
        typename catenae::svf<sample, 1, 1>::state st{};
        const std::vector<sample>                  y = through_svf<sample, 1>(*d, x, st);
        svf_pair<sample>                           ic{};
        const sample                               g = d->rows()[0][0];
        const sample                               k = d->rows()[0][1];
        const auto first                             = catenae::detail::two_pole_tick(g, k, d->derived()[0], ic, x[0]);
        const auto second                            = catenae::detail::two_pole_tick(g, k, d->derived()[0], ic, x[1]);
        EXPECT_TRUE(same_value(first.low, y[0]));
        EXPECT_TRUE(std::isinf(second.low));
        EXPECT_TRUE(std::isnan(y[1]));
    }

    // --- In fixed point ----------------------------------------------------------------------------

    /// A value within `limit`, the larger ones more often than the smaller, or one of its two ends.
    std::int64_t within(catenae_test::signal& s, double limit) {
        const double u = s.next<double>();
        const double v = u < 0.0 ? -std::sqrt(-u) : std::sqrt(u);
        return static_cast<std::int64_t>(limit * (std::fabs(v) > 0.99 ? (v < 0.0 ? -1.0 : 1.0) : v));
    }

    // One frame of one section and its three nodes beside a model written again from the requirement, in
    // 128 bits: over corners and dampings a split and a sharp band have, memory anywhere within its limit
    // and inputs anywhere within a joint's, so that the memory and each node are held. No memory within its limit takes
    // `v2` past 64 bits.
    //
    // @relation(CAT-BAND-NODES-009, scope=function)
    TEST(band_nodes_fixed, ASectionIsTheModelsBitForBit) {
        namespace fixed = crossover_fixed_support;
        catenae_test::signal s(107);
        fixed::account       met{};
        std::size_t          wrong = 0;
#if defined(CATENAE_TEST_EMULATED)
        constexpr int cases = 2000;
#else
        constexpr int cases = 200000;
#endif
        for (int i = 0; i < cases; ++i) {
            const auto g = static_cast<std::int32_t>(21083.0 * std::pow(101287.0, 0.5 * (s.next<double>() + 1.0)));
            const auto k = static_cast<std::int32_t>(67108864.0 * std::pow(2.0, 3.0 * s.next<double>() - 2.0));
            const fixed::section_words  w       = {g, k, fixed::pair_of(g, k)};
            fixed::memory<std::int64_t> m       = {within(s, 6485183463413514240.0), within(s, 6485183463413514240.0)};
            svf_pair<std::int64_t>      ic      = {m.ic1, m.ic2};
            const std::int64_t          x       = within(s, 2305843009213693952.0);
            const auto                  derived = catenae::detail::svf_derived(g, k);
            wrong += derived[0] != w.a.a1 || derived[1] != w.a.a2 ? 1U : 0U;
            const auto nodes = catenae::detail::two_pole_tick(g, k, derived, ic, x);
            const auto a     = fixed::advance(w, m, x, met);
            wrong += ic[0] != m.ic1 || ic[1] != m.ic2 ? 1U : 0U;
            wrong += catenae::detail::two_pole_low(nodes) != fixed::node_of(w, a, fixed::takes::low, met) ? 1U : 0U;
            wrong +=
                catenae::detail::two_pole_high(k, x, nodes) != fixed::node_of(w, a, fixed::takes::high, met) ? 1U : 0U;
            wrong += catenae::detail::two_pole_allpass(k, x, nodes) != fixed::node_of(w, a, fixed::takes::allpass, met)
                         ? 1U
                         : 0U;
        }
        std::printf("[ band nodes ] in fixed point over %d frames: the memory held %lu times and a node %lu\n", cases,
                    count_of(met.states), count_of(met.joints));
        EXPECT_EQ(wrong, 0U);
        EXPECT_EQ(met.words, 0U);
        EXPECT_GT(met.states, 0U);
        EXPECT_GT(met.joints, 0U);
    }

    // A node is rounded half up, and once: at a value of its last bit and a half, worked by hand. With the
    // memory empty and g = k = 1, a1 = a2 = 1/3, and an input of 9 gives v1 = 3 and v2 = 3: the high node 9 - 3 - 3,
    // the all-pass 9 - 6.
    //
    // @relation(CAT-BAND-NODES-009, scope=function)
    TEST(band_nodes_fixed, ANodeIsRoundedOnce) {
        constexpr std::int32_t unit    = 67108864; // 1 in Q5.26
        const auto             derived = catenae::detail::svf_derived(unit, unit);
        svf_pair<std::int64_t> ic      = {0, 0};
        const auto             nodes   = catenae::detail::two_pole_tick(unit, unit, derived, ic, std::int64_t{9});
        EXPECT_EQ(nodes.v1, 3);
        EXPECT_EQ(nodes.v2, 3);
        EXPECT_EQ(ic[0], 6);
        EXPECT_EQ(ic[1], 6);
        EXPECT_EQ(catenae::detail::two_pole_low(nodes), 3);
        EXPECT_EQ(catenae::detail::two_pole_high(unit, std::int64_t{9}, nodes), 3);
        EXPECT_EQ(catenae::detail::two_pole_allpass(unit, std::int64_t{9}, nodes), 3);
        // k = 1/2: x - v1 / 2 - v2 = 4.5, up to 5; and of the negative of each, -4.5, up to -4.
        const catenae::detail::svf_nodes<std::int64_t> other = {-3, -3};
        EXPECT_EQ(catenae::detail::two_pole_high(unit / 2, std::int64_t{9}, nodes), 5);
        EXPECT_EQ(catenae::detail::two_pole_high(unit / 2, std::int64_t{-9}, other), -4);
        EXPECT_EQ(catenae::detail::two_pole_allpass(unit / 4, std::int64_t{9}, nodes), 8);
        EXPECT_EQ(catenae::detail::two_pole_allpass(unit / 4, std::int64_t{-9}, other), -7);
    }

} // namespace
