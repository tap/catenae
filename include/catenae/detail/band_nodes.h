/// @file band_nodes.h
/// @brief What a split and a band are made of: a state-variable section's nodes, a first-order
/// section, and for each order from 1 to 16 the sections of a two-way split's side and of the
/// all-pass its two sides sum to.
///
/// `svf` hands out one number a frame, its row's mix. A split wants the low-pass and the high-pass
/// of one section at once, and an all-pass or a band wants its node and no mix. `two_pole_tick` runs
/// the kernel's own advance (`svf_advance`, `catenae/detail/svf_kernel.h`) and forms each node as
/// `svf`'s row of that response forms it: low is v2, band is v1 and high is (v0 - k v1) - v2; the
/// all-pass is v0 - (2 k) v1 and the notch v0 - k v1. So while every node is finite, a node is `svf`'s
/// output in value. A zero alone may differ in its sign, since `svf` adds the products of the row's
/// zero mixes, which makes a -0 a +0; and an infinite node is where `svf`, by the same products,
/// gives a NaN. The all-pass composed of the three nodes, low - k band + high, is the same response
/// rounded otherwise, and is not `svf`'s.
///
/// In fixed point, over the 64-bit states of q31 and Q4.27, `two_pole_tick` gives the advance's own
/// `v1` and `v2`, and each node is formed where it is read, since it costs a sum: `two_pole_low` is
/// v2, and `two_pole_high` and `two_pole_allpass` are the sums above formed exactly and rounded once,
/// half up. Each is held to what one section may hand the next, 64 of the format's full scales, as
/// `svf` holds its joints. The `k` of a Butterworth's pair is then a Q5.26 word, rounded once.
///
/// The first-order section is Zavalishin's trapezoidal one ("The Art of VA Filter Design", rev.
/// 2.1.2, 3.10): one word, G = g / (1 + g), and one value of memory a channel. It is the bilinear
/// transform of 1 / (s + 1) as the second-order one is of 1 / (s^2 + k s + 1), so sections of both
/// kinds at one corner keep the analogue prototype's sums.
///
/// A split's order is 6 dB an octave a step. An odd one is a Butterworth pair, a low-pass and a
/// high-pass of that order (Garde, "All-Pass Crossover Systems", J. Audio Eng. Soc. 28(9), 1980); an
/// even one is Linkwitz-Riley, each side the Butterworth of half the order run twice (Linkwitz,
/// "Active Crossover Networks for Noncoincident Drivers", J. Audio Eng. Soc. 24(1), 1976; Lipshitz
/// and Vanderkooy, "In-Phase Crossover Network Design", 34(11), 1986). Low plus high, the high side
/// inverted at 2, 6, 10 and 14, is an all-pass. A list names its sections in the order they run:
/// the first-order section first, then the pairs with the sharpest last, and an even order's run
/// twice. At 2, 6, 10 and 14 the Butterworth has a real pole and a side has it twice, so the side
/// opens with one section of Q 1/2 in place of two of first order, and the pairs run twice after it.
///
/// | Contract    |                                                                                        |
/// |-------------|----------------------------------------------------------------------------------------|
/// | Two poles   | `svf`'s words g, k, a1, a2 and its two values of memory; low, band and high of a frame |
/// | One pole    | `v = G (x - s); low = v + s; s = low + v; high = x - low`; its all-pass low - high     |
/// | Butterworth | pair i of order N has `k = 1 / Q`, `Q = 1 / (2 sin((2 j + 1) pi / 2 N))`, j = N/2-1-i  |
/// | Lists       | each section's kind and `k`; every section of a list is at the split's one corner      |
/// | Formats     | float and double; the second-order section also over int64 states, q31's and Q4.27's   |
/// | Fixed nodes | exact sums, rounded half up once and held to 64 of the format's full scales            |
/// | Contraction | what is said of bits and of values holds with it off                                   |
/// | Limits      | low + high run is the all-pass run to a rounding that grows as the corner falls        |
///
/// Its requirements, @reqref{CAT-BAND-NODES-001} to @reqref{CAT-BAND-NODES-008}, are in
/// `requirements/band_nodes.sdoc`, its limits @reqref{CAT-BAND-NODES-003},
/// @reqref{CAT-BAND-NODES-007} and @reqref{CAT-BAND-NODES-008}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_DETAIL_BAND_NODES_H
#define CATENAE_DETAIL_BAND_NODES_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "catenae/compiler.h"
#include "catenae/detail/svf_kernel.h"
#include "catenae/namespace.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    // --- A second-order section ----------------------------------------------------------------

    /// The three nodes of one frame of a second-order section.
    template <typename T>
    struct two_pole_nodes {
        T low;  ///< the low-pass
        T band; ///< the band-pass, of gain 1/k at the corner
        T high; ///< the high-pass
    };

    /// One frame of one second-order section of the words `g`, `k` and `derived`, which
    /// `svf_derived(g, k)` makes: its nodes for the input `x`, the states `ic` moved on.
    template <typename T>
    CATENAE_ALWAYS_INLINE constexpr two_pole_nodes<T> two_pole_tick(T g, T k, const svf_pair<T>& derived,
                                                                    svf_pair<T>& ic, T x) noexcept {
        static_assert(std::is_floating_point<T>::value, "catenae: a section's nodes are float's or double's");
        const svf_nodes<T> v = svf_advance(g, derived, ic, x);
        return {v.v2, v.v1, (x - k * v.v1) - v.v2};
    }

    /// The low-pass and the high-pass of a frame, as what reads one node a section names them in every
    /// format.
    template <typename T>
    CATENAE_ALWAYS_INLINE constexpr T two_pole_low(const two_pole_nodes<T>& nodes) noexcept {
        return nodes.low;
    }

    template <typename T>
    CATENAE_ALWAYS_INLINE constexpr T two_pole_high(T, T, const two_pole_nodes<T>& nodes) noexcept {
        return nodes.high;
    }

    /// The section's all-pass, from a frame's input and its nodes.
    template <typename T>
    CATENAE_ALWAYS_INLINE constexpr T two_pole_allpass(T k, T x, const two_pole_nodes<T>& nodes) noexcept {
        return x - (T{2} * k) * nodes.band;
    }

    /// The section's notch, from a frame's input and its nodes.
    template <typename T>
    CATENAE_ALWAYS_INLINE constexpr T two_pole_notch(T k, T x, const two_pole_nodes<T>& nodes) noexcept {
        return x - k * nodes.band;
    }

    // --- The second-order section in fixed point, over int64 states ------------------------------

    /// One frame of one fixed second-order section, for an input within the joint's limit: the
    /// advance's `v1` and `v2`, the states `ic` moved on. The nodes are the three functions below.
    CATENAE_ALWAYS_INLINE svf_nodes<std::int64_t> two_pole_tick(std::int32_t                  g, std::int32_t,
                                                                const svf_pair<std::int32_t>& derived,
                                                                svf_pair<std::int64_t>& ic, std::int64_t x) noexcept {
        return svf_advance(g, derived, ic, x);
    }

    /// The fixed section's low-pass, `v2` held to the joint's limit.
    CATENAE_ALWAYS_INLINE constexpr std::int64_t two_pole_low(const svf_nodes<std::int64_t>& nodes) noexcept {
        constexpr std::int64_t joint = k_svf_joint_limit<std::int64_t>;
        return nodes.v2 > joint ? joint : (nodes.v2 < -joint ? -joint : nodes.v2);
    }

    /// The fixed section's high-pass, `x - k v1 - v2`, exact and rounded half up once, held to the
    /// joint's limit.
    CATENAE_ALWAYS_INLINE constexpr std::int64_t two_pole_high(std::int32_t k, std::int64_t x,
                                                               const svf_nodes<std::int64_t>& nodes) noexcept {
        constexpr std::int64_t joint = k_svf_joint_limit<std::int64_t>;
        svf_sum                sum{0, 0};
        sum.add(-k, nodes.v1);
        sum.add_row_one(x);
        sum.add_row_one(-nodes.v2);
        return sum.rounded(26, -joint, joint);
    }

    /// The fixed section's all-pass, `x - 2 k v1`, the same way, for a `k` below 16.
    CATENAE_ALWAYS_INLINE constexpr std::int64_t two_pole_allpass(std::int32_t k, std::int64_t x,
                                                                  const svf_nodes<std::int64_t>& nodes) noexcept {
        constexpr std::int64_t joint = k_svf_joint_limit<std::int64_t>;
        svf_sum                sum{0, 0};
        sum.add(-2 * k, nodes.v1);
        sum.add_row_one(x);
        return sum.rounded(26, -joint, joint);
    }

    // --- A first-order section -----------------------------------------------------------------

    /// The two nodes of one frame of a first-order section.
    template <typename T>
    struct one_pole_nodes {
        T low;  ///< the low-pass
        T high; ///< the high-pass, the input less the low-pass
    };

    /// A first-order section's word, G = g / (1 + g).
    template <typename T>
    constexpr T one_pole_derived(T g) noexcept {
        return g / (T{1} + g);
    }

    /// One frame of one first-order section of the word `derived`: its nodes for the input `x`, the
    /// state `s` moved on.
    template <typename T>
    CATENAE_ALWAYS_INLINE constexpr one_pole_nodes<T> one_pole_tick(T derived, T& s, T x) noexcept {
        static_assert(std::is_floating_point<T>::value, "catenae: a section's nodes are float's or double's");
        const T v   = derived * (x - s);
        const T low = v + s;
        s           = low + v;
        return {low, x - low};
    }

    /// The section's all-pass, from a frame's nodes.
    template <typename T>
    CATENAE_ALWAYS_INLINE constexpr T one_pole_allpass(const one_pole_nodes<T>& nodes) noexcept {
        return nodes.low - nodes.high;
    }

    // --- The Butterworth low-pass of order 1 to 16 ---------------------------------------------

    /// The highest order a Butterworth, and a split, has here.
    inline constexpr std::size_t k_butterworth_orders = 16;

    /// The Qs of orders 1 to 16, 1 / (2 sin((2 j + 1) pi / (2 order))) (Oppenheim and Schafer,
    /// "Discrete-Time Signal Processing", 3rd ed., 7.2), each order's ascending: the double nearest
    /// each, and in float that double's cast.
    // clang-format off
    template <typename T>
    inline constexpr std::array<T, 64> k_butterworth_q = {
        // order 2
        static_cast<T>(0.70710678118654752),
        // order 3
        static_cast<T>(1.00000000000000000),
        // order 4
        static_cast<T>(0.54119610014619698), static_cast<T>(1.30656296487637653),
        // order 5
        static_cast<T>(0.61803398874989485), static_cast<T>(1.61803398874989485),
        // order 6
        static_cast<T>(0.51763809020504152), static_cast<T>(0.70710678118654752), static_cast<T>(1.93185165257813657),
        // order 7
        static_cast<T>(0.55495813208737119), static_cast<T>(0.80193773580483825), static_cast<T>(2.24697960371746706),
        // order 8
        static_cast<T>(0.50979557910415917), static_cast<T>(0.60134488693504528), static_cast<T>(0.89997622313641570),
        static_cast<T>(2.56291544774150618),
        // order 9
        static_cast<T>(0.53208888623795607), static_cast<T>(0.65270364466613930), static_cast<T>(1.00000000000000000),
        static_cast<T>(2.87938524157181677),
        // order 10
        static_cast<T>(0.50623256289400147), static_cast<T>(0.56116311881718040), static_cast<T>(0.70710678118654752),
        static_cast<T>(1.10134463229263331), static_cast<T>(3.19622661074983077),
        // order 11
        static_cast<T>(0.52110855811320272), static_cast<T>(0.59435114443714041), static_cast<T>(0.76352111843336756),
        static_cast<T>(1.20361562377556506), static_cast<T>(3.51333709166613519),
        // order 12
        static_cast<T>(0.50431448029007636), static_cast<T>(0.54119610014619698), static_cast<T>(0.63023620700513223),
        static_cast<T>(0.82133981585229079), static_cast<T>(1.30656296487637653), static_cast<T>(3.83064878777019433),
        // order 13
        static_cast<T>(0.51496391547486370), static_cast<T>(0.56468078087914634), static_cast<T>(0.66799307988788646),
        static_cast<T>(0.88018135763075551), static_cast<T>(1.41002004842652920), static_cast<T>(4.14811490527937750),
        // order 14
        static_cast<T>(0.50316378829008900), static_cast<T>(0.52972648625614517), static_cast<T>(0.59051105478703305),
        static_cast<T>(0.70710678118654752), static_cast<T>(0.93979295999380745), static_cast<T>(1.51387132154284509),
        static_cast<T>(4.46570213519025334),
        // order 15
        static_cast<T>(0.51117029743251464), static_cast<T>(0.54731813925302337), static_cast<T>(0.61803398874989485),
        static_cast<T>(0.74723827493230433), static_cast<T>(1.00000000000000000), static_cast<T>(1.61803398874989485),
        static_cast<T>(4.78338611675281307),
        // order 16
        static_cast<T>(0.50241928618815571), static_cast<T>(0.52249861493968888), static_cast<T>(0.56694403481635770),
        static_cast<T>(0.64682178335999013), static_cast<T>(0.78815462345125022), static_cast<T>(1.06067768599034747),
        static_cast<T>(1.72244709823833393), static_cast<T>(5.10114861868916386)
    };
    // clang-format on

    /// The Q of pair `i` of the Butterworth of `order`, the sharpest pair last.
    template <typename T>
    constexpr T butterworth_q(std::size_t order, std::size_t i) noexcept {
        return k_butterworth_q<T>[((order - 1) * (order - 1)) / 4 + i];
    }

    /// The `k` of that pair, as `svf`'s designer makes it: 1 over its Q in T.
    template <typename T>
    constexpr T butterworth_k(std::size_t order, std::size_t i) noexcept {
        return T{1} / butterworth_q<T>(order, i);
    }

    /// The same as a fixed section's word: 1 over the Q in double, rounded once to Q5.26. For constant
    /// expressions, so that no image computes in double.
    constexpr std::int32_t butterworth_k_word(std::size_t order, std::size_t i) noexcept {
        return static_cast<std::int32_t>(butterworth_k<double>(order, i) * 67108864.0 + 0.5);
    }

    // --- A two-way split of order 1 to 16, and the all-pass its sides sum to --------------------

    /// What a section of a list is.
    enum class section_kind : std::uint8_t {
        one_pole, ///< first order: one value of memory a channel
        two_pole, ///< second order: two
    };

    /// A section of a list. Every one is at the split's corner, so a list holds no `g`.
    template <typename T>
    struct split_section {
        section_kind kind; ///< first or second order
        T            k;    ///< a second-order section's 1/Q; 0 in a first-order one, which has none
    };

    /// The values of memory a channel a section takes.
    constexpr std::size_t section_memory(section_kind kind) noexcept {
        return kind == section_kind::one_pole ? 1 : 2;
    }

    /// The order of the Butterworth a side runs: an odd order's own, half of an even one.
    constexpr std::size_t split_prototype(std::size_t order) noexcept {
        return order % 2 != 0 ? order : order / 2;
    }

    /// Whether the high side is inverted for the two sides to sum to an all-pass, at 2, 6, 10 and
    /// 14: an even order whose half is odd, so whose side has a real pole twice.
    constexpr bool split_inverts_high(std::size_t order) noexcept {
        return order % 2 == 0 && (order / 2) % 2 != 0;
    }

    /// How many sections one side of a split of `order` has.
    constexpr std::size_t split_section_count(std::size_t order) noexcept {
        const std::size_t prototype = split_prototype(order);
        const std::size_t passes    = order % 2 != 0 ? 1 : 2;
        return passes * (prototype / 2) + (prototype % 2 != 0 ? std::size_t{1} : std::size_t{0});
    }

    /// One side of a two-way split of `Order`, in the order its sections run. The low side takes each
    /// section's low node and the high side its high one, the last inverted where
    /// `split_inverts_high(Order)`; the two sides' first sections are one section of one input.
    template <typename T, std::size_t Order>
    constexpr std::array<split_section<T>, split_section_count(Order)> split_sections() noexcept {
        static_assert(Order >= 1 && Order <= k_butterworth_orders, "catenae: a split's order is 1 to 16");
        constexpr std::size_t                                    prototype = split_prototype(Order);
        std::array<split_section<T>, split_section_count(Order)> list{};
        std::size_t                                              at = 0;
        if constexpr (Order % 2 != 0) {
            list[at++] = {section_kind::one_pole, T{0}};
        }
        else if constexpr (split_inverts_high(Order)) {
            list[at++] = {section_kind::two_pole, T{2}}; // Q 1/2, the two real poles
        }
        while (at < list.size()) {
            for (std::size_t i = 0; i < prototype / 2; ++i) {
                list[at++] = {section_kind::two_pole, butterworth_k<T>(prototype, i)};
            }
        }
        return list;
    }

    /// Whether pair `i` of the Butterworth of an odd `order` N is in the all-pass its low-pass and
    /// high-pass sum to, (1 + s^N) / B(s). B's poles are at the angles pi m / N of the left
    /// half-plane and the numerator's roots at its odd multiples of pi / N, so those cancel the poles
    /// of odd m, the real one among them, and leave the pairs of even m. Pair i, counted from the
    /// flattest, is at m = (N + 1) / 2 + j, j counted from the sharpest.
    constexpr bool allpass_keeps_pair(std::size_t order, std::size_t i) noexcept {
        const std::size_t j = order / 2 - 1 - i;
        return ((order + 1) / 2 + j) % 2 == 0;
    }

    /// How many sections the all-pass of a split of `order` has.
    constexpr std::size_t allpass_section_count(std::size_t order) noexcept {
        if (order % 2 == 0) {
            const std::size_t half = order / 2;
            return half / 2 + half % 2;
        }
        std::size_t count = 0;
        for (std::size_t i = 0; i < order / 2; ++i) {
            count += allpass_keeps_pair(order, i) ? std::size_t{1} : std::size_t{0};
        }
        return count;
    }

    /// The all-pass the two sides of a split of `Order` sum to, in the order its sections run, each
    /// giving its all-pass node. An even order's is the Butterworth of half the order as all-passes,
    /// its real pole a first-order section; an odd order's the pairs `allpass_keeps_pair` keeps, none
    /// at order 1, whose sides sum to the input.
    template <typename T, std::size_t Order>
    constexpr std::array<split_section<T>, allpass_section_count(Order)> allpass_sections() noexcept {
        static_assert(Order >= 1 && Order <= k_butterworth_orders, "catenae: a split's order is 1 to 16");
        std::array<split_section<T>, allpass_section_count(Order)> list{};
        if constexpr (Order > 1) {
            constexpr std::size_t prototype = split_prototype(Order);
            std::size_t           at        = 0;
            if constexpr (split_inverts_high(Order)) {
                list[at++] = {section_kind::one_pole, T{0}};
            }
            for (std::size_t i = 0; i < prototype / 2; ++i) {
                if (Order % 2 == 0 || allpass_keeps_pair(Order, i)) {
                    list[at++] = {section_kind::two_pole, butterworth_k<T>(prototype, i)};
                }
            }
        }
        return list;
    }

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_DETAIL_BAND_NODES_H
