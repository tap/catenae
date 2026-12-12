/// @file test_iir_composition.cpp
/// @brief The recursive half-bands and the guard band filter in a chain with each other and with
/// the FIR stages (include/catenae/iir_halfband.h, guard_band.h): the same bits for any split into calls,
/// silence after the chain's tail, the exact latency an all-FIR chain keeps with the linear form,
/// the nominal latency a recursion leaves, and the offering table's latencies.
//
// Copyright 2026 Timothy Place
//
// Carried from SampleRateTap's rational/tests/test_iir_composition.cpp at 4496888, as tests of
// catenae's chains through their own entry: the chains and the pinned numbers are SampleRateTap's.

#include <algorithm>
#include <array>
#include <cmath>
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
#include "catenae/compiler.h"
#include "catenae/guard_band.h"
#include "catenae/iir_cascade.h"
#include "catenae/iir_halfband.h"
#include "catenae/profile.h"
#include "catenae/rational_chain.h"
#include "catenae/resample.h"
#include "test_iir_measure.h"

namespace {

    namespace m = catenae_test::iir_measure;
    using catenae::guard_phase;
    using catenae::half_band_kind;
    using catenae::iir_phase;

#if defined(CATENAE_TEST_EMULATED)
    constexpr std::size_t k_shorter = 4; // under an emulator: a quarter of each run
#else
    constexpr std::size_t k_shorter = 1;
#endif

    template <typename S>
    class iir_composition_formats : public ::testing::Test {};

    using formats = ::testing::Types<float, double, catenae::q15, catenae::q31, catenae::q4_27>;
    TYPED_TEST_SUITE(iir_composition_formats, formats, );

    /// The chain `a | b | c` writes.
    template <typename... Stages>
    using piped = decltype((... | std::declval<const Stages&>()));

    /// SampleRateTap's mixed chains over `Ch` channels at a profile, the guard band filter in
    /// `Form` at the setting of the half-band beside it.
    template <typename S, std::size_t Ch, typename Profile, guard_phase Form>
    struct mixed {
        template <half_band_kind Kind>
        using guard = catenae::guard_band<S, Ch, Kind, Profile, Form>;

        using iir_up   = catenae::iir_up2<S, Ch, Profile, 1, iir_phase::nonlinear>;
        using iir_down = catenae::iir_down2<S, Ch, Profile, 1, iir_phase::nonlinear>;
        using near_up  = catenae::iir_up2<S, Ch, Profile, 1, iir_phase::near_linear>;

        /// A recursive up by 2 and an FIR up by 3, the filter before them: 8 to 48 kHz.
        using up = piped<guard<half_band_kind::nonlinear>, iir_up, catenae::up3<S, Ch, Profile, 2>>;

        /// The mirror: an FIR down by 3, a recursive down by 2, then the filter.
        using down = piped<catenae::down3<S, Ch, Profile, 2>, iir_down, guard<half_band_kind::nonlinear>>;

        /// Before an FIR interpolator and after an FIR decimator.
        using fir_up   = piped<guard<half_band_kind::fir>, catenae::up2<S, Ch, Profile>>;
        using fir_down = piped<catenae::down2<S, Ch, Profile>, guard<half_band_kind::fir>>;

        /// Before a near-linear interpolator, and after a near-linear cascade by 8.
        using near_linear_up = piped<guard<half_band_kind::near_linear>, near_up>;
        using cascade =
            piped<catenae::iir_down_by<S, Ch, 8, Profile, iir_phase::near_linear>, guard<half_band_kind::near_linear>>;

        /// After the named FIR chain by 8.
        using named_fir = piped<catenae::down_by8<S, Ch, Profile>, guard<half_band_kind::fir>>;
    };

    // ---- Splits into calls ---------------------------------------------------------------------

    /// One input in a single call, and in calls of 1, 5, 64 and 129 frames: the same bits.
    template <typename Chain>
    void splitting_is_bit_identical(std::size_t frames) {
        using v                  = typename Chain::input_port::value_type;
        constexpr std::size_t ch = m::instance<Chain>::in_channels;
        const std::size_t     n  = frames / k_shorter;
        const std::vector<v>  x  = m::noise<v>(n * ch, 0x2468u);
        m::instance<Chain>    whole;
        const std::vector<v>  ref = whole.run(x);
        for (const std::size_t per_call : {std::size_t{1}, std::size_t{5}, std::size_t{64}, std::size_t{129}}) {
            m::instance<Chain> c;
            std::vector<v>     y;
            for (std::size_t at = 0; at < n; at += per_call) {
                const std::size_t take = std::min(per_call, n - at);
                std::vector<v>    part(c.outputs_for(take) * ch);
                ASSERT_EQ(c.process(x.data() + at * ch, take, part.data()) * ch, part.size());
                y.insert(y.end(), part.begin(), part.end());
            }
            ASSERT_EQ(y.size(), ref.size()) << "calls of " << per_call;
            EXPECT_TRUE(std::equal(y.begin(), y.end(), ref.begin(),
                                   [](v a, v b) { return std::memcmp(&a, &b, sizeof(v)) == 0; }))
                << "calls of " << per_call;
        }
    }

    template <typename S, typename Profile, guard_phase Form>
    void mixed_chains_split_alike() {
        using chains = mixed<S, 2, Profile, Form>;
        splitting_is_bit_identical<typename chains::up>(300);
        splitting_is_bit_identical<typename chains::down>(900);
        splitting_is_bit_identical<typename chains::fir_up>(300);
        splitting_is_bit_identical<typename chains::fir_down>(600);
        splitting_is_bit_identical<typename chains::near_linear_up>(300);
        splitting_is_bit_identical<typename chains::cascade>(1600);
        splitting_is_bit_identical<typename chains::named_fir>(1600);
    }

    // SampleRateTap's iir_composition_test.MixedChainsAreBitIdenticalForAnySplit; balanced too,
    // whose Q15 linear form runs a Q15 row two taps longer than the double row.
    // @relation(CAT-IIR-HALFBAND-001, CAT-GUARD-BAND-001, scope=function)
    TYPED_TEST(iir_composition_formats, MixedChainsAreBitIdenticalForAnySplit) {
        mixed_chains_split_alike<TypeParam, catenae::economy, guard_phase::nonlinear>();
        mixed_chains_split_alike<TypeParam, catenae::balanced, guard_phase::nonlinear>();
        mixed_chains_split_alike<TypeParam, catenae::transparent, guard_phase::nonlinear>();
        mixed_chains_split_alike<TypeParam, catenae::economy, guard_phase::linear>();
        mixed_chains_split_alike<TypeParam, catenae::balanced, guard_phase::linear>();
        mixed_chains_split_alike<TypeParam, catenae::transparent, guard_phase::linear>();
    }

    // ---- The tail ------------------------------------------------------------------------------

    /// Whether a stage's type states a residue. A double stage's does not fit a float and is
    /// stated as float's smallest positive value, which the host's flush-to-zero reads as zero
    /// in a comparison made at run time, and which a compiler may or may not have folded before
    /// then. So it is read here from the types, in constant expressions: a recursive stage's is
    /// its type's; a chain's is any of its stages'; and a stage whose residue is its object's
    /// (the FIR ones) states none. The chain's own answer is then read by its bits.
    template <typename T, typename = void>
    struct states_a_residue : std::false_type {};

    template <typename T>
    struct states_a_residue<T, std::void_t<decltype(T::flush_residue())>>
    : std::integral_constant<bool, (T::flush_residue() > 0.0f)> {};

    template <typename... Stages>
    struct states_a_residue<catenae::chain<Stages...>, void>
    : std::integral_constant<bool, (states_a_residue<Stages>::value || ...)> {};

    /// After noise and then the chain's tail of zero frames, the next 512 frames in write silence:
    /// exactly, in fixed point and where no floating stage of the chain states a residue; else
    /// within SampleRateTap's bound for a cycle carried through the stages after it, 64 times the
    /// smallest normal. (Where no control bit governs the format, the subnormal residue instead.)
    template <typename Chain>
    void silent_after_the_tail(std::size_t fed) {
        using v                     = typename Chain::input_port::value_type;
        constexpr std::size_t ch    = m::instance<Chain>::in_channels;
        double                bound = 0.0;
        m::instance<Chain>    c;
        if constexpr (std::is_floating_point<v>::value) {
            constexpr bool flushed = CATENAE_FLUSH_TO_ZERO != 0 && catenae::detail::k_subnormal_control<v>;
            const double   normal  = static_cast<double>(std::numeric_limits<v>::min());
            const double   cycles  = 64.0 * normal;
            const double   gradual = 1024.0 * static_cast<double>(std::numeric_limits<v>::denorm_min());
            bound                  = states_a_residue<Chain>::value ? cycles : 0.0;
            // The chain's own answer agrees in float and in double (CAT-CHAIN-018), read by its
            // bits: in double it is a subnormal, zero to a comparison where the thread flushes,
            // and through a volatile, so that the compiler does not compare the float instead.
            const float   stated = c.chain().flush_residue();
            std::uint32_t bits   = 0;
            std::memcpy(&bits, &stated, sizeof bits);
            volatile std::uint32_t held = bits;
            ASSERT_EQ(held != 0, states_a_residue<Chain>::value);
            bound = flushed ? bound : std::max(bound, gradual);
        }
        static_cast<void>(c.run(m::noise<v>(fed / k_shorter * ch, 0x6161u)));
        c.skip_zeros(c.chain().tail_frames());
        for (const v e : c.run_zeros(512)) {
            ASSERT_LE(std::fabs(m::to_unit(e)), bound) << "past the chain's tail";
        }
    }

    template <typename S, typename Profile, guard_phase Form>
    void mixed_chains_are_silent_after_their_tails() {
        using chains = mixed<S, 1, Profile, Form>;
        silent_after_the_tail<typename chains::up>(120);
        silent_after_the_tail<typename chains::fir_up>(120);
        silent_after_the_tail<typename chains::near_linear_up>(120);
        silent_after_the_tail<typename chains::down>(600);
        silent_after_the_tail<typename chains::fir_down>(300);
        silent_after_the_tail<typename chains::cascade>(800);
        silent_after_the_tail<typename chains::named_fir>(800);
    }

    // SampleRateTap's iir_composition_test.FlushEqualsZeroPaddingBitForBitInMixedChains, as catenae
    // has it: a chain's flush is its tail of zero frames, so what is left to pin is the silence
    // after it, at super_economy (order 5 behind the nonlinear half-band drains, order 7 behind the
    // others may cycle), economy and transparent.
    // @relation(CAT-IIR-HALFBAND-002, CAT-GUARD-BAND-002, CAT-CHAIN-018, scope=function)
    TYPED_TEST(iir_composition_formats, MixedChainsAreSilentAfterTheirTails) {
        mixed_chains_are_silent_after_their_tails<TypeParam, catenae::super_economy, guard_phase::nonlinear>();
        mixed_chains_are_silent_after_their_tails<TypeParam, catenae::economy, guard_phase::nonlinear>();
        mixed_chains_are_silent_after_their_tails<TypeParam, catenae::transparent, guard_phase::nonlinear>();
        mixed_chains_are_silent_after_their_tails<TypeParam, catenae::super_economy, guard_phase::linear>();
        mixed_chains_are_silent_after_their_tails<TypeParam, catenae::economy, guard_phase::linear>();
        mixed_chains_are_silent_after_their_tails<TypeParam, catenae::transparent, guard_phase::linear>();
    }

    // ---- Latency -------------------------------------------------------------------------------

    template <typename S, half_band_kind Kind, typename Profile, guard_phase Form>
    using guard = catenae::guard_band<S, 1, Kind, Profile, Form>;

    constexpr bool same(catenae::ratio a, catenae::ratio b) {
        return static_cast<std::uint64_t>(a.up) * b.down == static_cast<std::uint64_t>(b.up) * a.down;
    }

    // SampleRateTap's iir_composition.TheLinearFormKeepsAnAllFirChainsExactLatency: the chain sums
    // the linear form's (N - 1) / 2 with the FIR stages' own: after the FIR half-band decimator
    // (19/2 + 49/2 = 34 frames at economy), after the named FIR chain by 8, and before the FIR
    // half-band interpolator (49/2 x 2 + 19 = 68 output frames), where the impulse response
    // delays every passband frequency by exactly that. In Q15 economy's row is as long as the
    // double row and super_economy's and balanced's two taps longer.
    // @relation(CAT-GUARD-BAND-002, scope=function)
    TEST(iir_composition, TheLinearFormKeepsAnAllFirChainsExactLatency) {
        using k           = half_band_kind;
        constexpr auto li = guard_phase::linear;
        using down        = piped<catenae::down2<double, 1>, guard<double, k::fir, catenae::economy, li>>;
        using by8         = piped<catenae::down_by8<double, 1>, guard<double, k::fir, catenae::economy, li>>;
        using up          = piped<guard<double, k::fir, catenae::economy, li>, catenae::up2<double, 1>>;
        static_assert(down::has_exact_latency && same(down::exact_latency, catenae::ratio{34, 1}),
                      "19/2 + 49/2 frames after the FIR half-band down");
        static_assert(by8::has_exact_latency && up::has_exact_latency, "an all-FIR chain's latency is exact");
        const catenae::ratio by8_alone = catenae::down_by8<double, 1>::exact_latency;
        EXPECT_TRUE(
            same(by8::exact_latency, catenae::ratio{by8_alone.up * 2 + 49 * by8_alone.down, by8_alone.down * 2}));
        const by8 chain_by8{};
        EXPECT_EQ(chain_by8.latency().deviation, 0.0f);
        static_assert(same(up::exact_latency, catenae::ratio{68, 1}), "49/2 x 2 + 19 output frames");
        const std::vector<double> h = m::impulse_response<up>(256);
        for (const double t : {0.0, 0.25, 0.5, 0.9}) {
            EXPECT_NEAR(m::group_delay(h, t * (3.0 / 8.0) / 2.0), 68.0, 1e-6) << t;
        }
        using q         = catenae::q15;
        using economy15 = piped<catenae::down2<q, 1>, guard<q, k::fir, catenae::economy, li>>;
        using super15 =
            piped<catenae::down2<q, 1, catenae::super_economy>, guard<q, k::fir, catenae::super_economy, li>>;
        using balanced15 = piped<catenae::down2<q, 1, catenae::balanced>, guard<q, k::fir, catenae::balanced, li>>;
        static_assert(same(economy15::exact_latency, catenae::ratio{34, 1}), "Q15's economy row is as long");
        const catenae::ratio se = catenae::down2<q, 1, catenae::super_economy>::exact_latency;
        const catenae::ratio ba = catenae::down2<q, 1, catenae::balanced>::exact_latency;
        EXPECT_TRUE(same(super15::exact_latency, catenae::ratio{se.up * 2 + 39 * se.down, se.down * 2}));
        EXPECT_TRUE(same(balanced15::exact_latency, catenae::ratio{ba.up * 2 + 59 * ba.down, ba.down * 2}));
    }

    // SampleRateTap's iir_composition.TheNominalLatencyComposesOverMixedChains: a chain holding the
    // Chebyshev II has no exact latency; its nominal composes: before the nonlinear interpolator,
    // twice the filter's (it runs at the input rate) plus the stage's, and the chain's impulse
    // response is delayed by it at DC and within the deviation over the passband. After the FIR
    // decimator: its exact latency plus the filter's nominal.
    // @relation(CAT-IIR-HALFBAND-002, CAT-GUARD-BAND-002, scope=function)
    TEST(iir_composition, TheNominalLatencyComposesOverMixedChains) {
        using filter = guard<double, half_band_kind::nonlinear, catenae::economy, guard_phase::nonlinear>;
        using stage  = catenae::iir_up2<double, 1>;
        using up     = piped<filter, stage>;
        static_assert(!up::has_exact_latency, "a recursion delays each frequency its own way");
        const catenae::stage_latency g = filter{}.latency();
        const catenae::stage_latency u = stage{}.latency();
        const up                     chain_up{};
        const catenae::stage_latency l         = chain_up.latency();
        const auto                   nominal   = static_cast<double>(l.nominal);
        const auto                   deviation = static_cast<double>(l.deviation);
        EXPECT_NEAR(nominal, 2.0 * static_cast<double>(g.nominal) + static_cast<double>(u.nominal), 1e-5);
        EXPECT_NEAR(deviation, 2.0 * static_cast<double>(g.deviation) + static_cast<double>(u.deviation), 1e-5);
        const std::vector<double> h = m::impulse_response<up>(4096);
        EXPECT_NEAR(m::group_delay(h, 0.0), nominal, 1e-5);
        for (const double t : {0.0, 0.3, 0.6, 0.9, 1.0}) {
            const double delay = m::group_delay(h, t * (3.0 / 8.0) / 2.0);
            EXPECT_GE(delay, nominal - 1e-5) << t;
            EXPECT_LE(delay, nominal + deviation + 1e-5) << t;
        }
        EXPECT_NEAR(m::group_delay(h, (3.0 / 8.0) / 2.0), nominal + deviation, 1e-4) << "the edge's is the deviation";
        using fir_filter = guard<double, half_band_kind::fir, catenae::economy, guard_phase::nonlinear>;
        const piped<catenae::down2<double, 1>, fir_filter> down{};
        const catenae::stage_latency                       gf = fir_filter{}.latency();
        EXPECT_NEAR(static_cast<double>(down.latency().nominal), 19.0 / 2.0 + static_cast<double>(gf.nominal), 1e-5);
        EXPECT_NEAR(static_cast<double>(down.latency().deviation), static_cast<double>(gf.deviation), 1e-6);
    }

    // ---- All recursive, 8 to 48 kHz ------------------------------------------------------------

    /// 8 to 48 kHz and back with no FIR stage: the Chebyshev II at 8 kHz and iir_cascade.h's cascade
    /// by 6, a half-band at the low rate and the stage by 3 at the high-rate end.
    template <typename S, std::size_t Ch, typename Profile, iir_phase Phase>
    struct all_recursive {
        static constexpr half_band_kind kind =
            Phase == iir_phase::nonlinear ? half_band_kind::nonlinear : half_band_kind::near_linear;
        using filter = catenae::guard_band<S, Ch, kind, Profile, guard_phase::nonlinear>;
        using up     = piped<filter, catenae::iir_up_by<S, Ch, 6, Profile, Phase>>;
        using down   = piped<catenae::iir_down_by<S, Ch, 6, Profile, Phase>, filter>;
    };

    // @relation(CAT-IIR-CASCADE-003, CAT-GUARD-BAND-001, scope=function)
    TYPED_TEST(iir_composition_formats, AnAllRecursiveChainSplitsAlikeAndFallsSilent) {
        using s      = TypeParam;
        using stereo = all_recursive<s, 2, catenae::economy, iir_phase::nonlinear>;
        using near   = all_recursive<s, 2, catenae::transparent, iir_phase::near_linear>;
        static_assert(stereo::up::rate_ratio.up == 6 && stereo::up::rate_ratio.down == 1, "8 to 48 kHz");
        static_assert(stereo::down::rate_ratio.up == 1 && stereo::down::rate_ratio.down == 6, "48 to 8 kHz");
        splitting_is_bit_identical<typename stereo::up>(300);
        splitting_is_bit_identical<typename stereo::down>(1800);
        splitting_is_bit_identical<typename near::up>(300);
        splitting_is_bit_identical<typename near::down>(1800);
        using mono      = all_recursive<s, 1, catenae::economy, iir_phase::nonlinear>;
        using near_mono = all_recursive<s, 1, catenae::transparent, iir_phase::near_linear>;
        silent_after_the_tail<typename mono::up>(120);
        silent_after_the_tail<typename mono::down>(900);
        silent_after_the_tail<typename near_mono::up>(120);
        silent_after_the_tail<typename near_mono::down>(900);
    }

    // The nominal latency composes over it as over the mixed chains: six times the filter's (it
    // runs at 8 kHz) plus the cascade's, and the chain's impulse response is delayed by it at DC
    // and within the deviation over the passband.
    // @relation(CAT-IIR-CASCADE-003, CAT-GUARD-BAND-002, scope=function)
    TEST(iir_composition, AnAllRecursiveChainsNominalLatencyComposes) {
        using chains  = all_recursive<double, 1, catenae::economy, iir_phase::nonlinear>;
        using cascade = catenae::iir_up_by<double, 1, 6>;
        static_assert(!chains::up::has_exact_latency, "a recursion delays each frequency its own way");
        const catenae::stage_latency g = chains::filter{}.latency();
        const catenae::stage_latency u = cascade{}.latency();
        const typename chains::up    chain_up{};
        const catenae::stage_latency l         = chain_up.latency();
        const auto                   nominal   = static_cast<double>(l.nominal);
        const auto                   deviation = static_cast<double>(l.deviation);
        EXPECT_NEAR(nominal, 6.0 * static_cast<double>(g.nominal) + static_cast<double>(u.nominal), 1e-4);
        EXPECT_NEAR(deviation, 6.0 * static_cast<double>(g.deviation) + static_cast<double>(u.deviation), 1e-4);
        const std::vector<double> h = m::impulse_response<typename chains::up>(4096);
        EXPECT_NEAR(m::group_delay(h, 0.0), nominal, 1e-4);
        for (const double t : {0.0, 0.3, 0.6, 0.9, 1.0}) {
            const double delay = m::group_delay(h, t * (3.0 / 8.0) / 6.0);
            EXPECT_GE(delay, nominal - 1e-4) << t;
            EXPECT_LE(delay, nominal + deviation + 1e-4) << t;
        }
        std::printf("[ measured ] 8 to 48 kHz, all recursive at economy: %.2f frames at 48 kHz at DC and %.2f more at "
                    "the passband edge\n",
                    nominal, m::group_delay(h, (3.0 / 8.0) / 6.0) - nominal);
    }

    // ---- The offering table --------------------------------------------------------------------

    /// One row: the half-band's multiplies per output frame, and the chain's nominal latency and
    /// its deviation in output frames.
    struct offering {
        double multiplies;
        double nominal;
        double deviation;
    };

    /// By 2, down or up, a recursive variant alone (`Guard` < 0), with the Chebyshev II (0) or
    /// with the linear form (1) at the low rate, the filter at the variant's setting.
    template <typename S, typename Profile, iir_phase Phase, bool Down, int Guard>
    offering offered() {
        constexpr half_band_kind kind =
            Phase == iir_phase::nonlinear ? half_band_kind::nonlinear : half_band_kind::near_linear;
        constexpr guard_phase form        = Guard == 0 ? guard_phase::nonlinear : guard_phase::linear;
        using down                        = catenae::iir_down2<S, 1, Profile, 1, Phase>;
        using up                          = catenae::iir_up2<S, 1, Profile, 1, Phase>;
        using filter                      = guard<S, kind, Profile, form>;
        const double           multiplies = static_cast<double>(down::multiplies()) / (Down ? 1.0 : 2.0);
        catenae::stage_latency l{};
        if constexpr (Guard < 0) {
            l = Down ? down{}.latency() : up{}.latency();
        }
        else if constexpr (Down) {
            l = piped<down, filter>{}.latency();
        }
        else {
            l = piped<filter, up>{}.latency();
        }
        return {multiplies, static_cast<double>(l.nominal), static_cast<double>(l.deviation)};
    }

    /// The table's column of a profile: (down, up) x (nonlinear, near-linear) x (none, Chebyshev
    /// II, linear form).
    template <typename S, typename Profile>
    std::array<offering, 12> column() {
        constexpr auto nl = iir_phase::nonlinear;
        constexpr auto nr = iir_phase::near_linear;
        return {{offered<S, Profile, nl, true, -1>(), offered<S, Profile, nl, true, 0>(),
                 offered<S, Profile, nl, true, 1>(), offered<S, Profile, nr, true, -1>(),
                 offered<S, Profile, nr, true, 0>(), offered<S, Profile, nr, true, 1>(),
                 offered<S, Profile, nl, false, -1>(), offered<S, Profile, nl, false, 0>(),
                 offered<S, Profile, nl, false, 1>(), offered<S, Profile, nr, false, -1>(),
                 offered<S, Profile, nr, false, 0>(), offered<S, Profile, nr, false, 1>()}};
    }

    // SampleRateTap's iir_composition.TheOfferingTableIsMeasured, its latencies: by 2, down and up,
    // both recursive variants, every profile, with no guard band filter, the Chebyshev II or the
    // linear form: the chain's nominal latency in output frames with its passband deviation, as
    // SampleRateTap pins them, to 0.0005; and the half-band's multiplies per output frame.
    // (SampleRateTap's rows also count the filter's multiplies, which catenae's filter does not
    // state.)
    // @relation(CAT-IIR-HALFBAND-002, CAT-GUARD-BAND-002, scope=function)
    TEST(iir_composition, TheOfferingTablesLatenciesReproduceTheirPins) {
        const std::array<std::array<offering, 12>, 4> table = {
            {column<double, catenae::super_economy>(), column<double, catenae::economy>(),
             column<double, catenae::balanced>(), column<double, catenae::transparent>()}};
        constexpr std::array<const char*, 4>  names = {"super_economy", "economy", "balanced", "transparent"};
        constexpr std::array<const char*, 12> rows  = {
            "down 2 nonlinear",   "down 2 nonlinear + Chebyshev II",   "down 2 nonlinear + linear form",
            "down 2 near-linear", "down 2 near-linear + Chebyshev II", "down 2 near-linear + linear form",
            "up 2 nonlinear",     "up 2 nonlinear + Chebyshev II",     "up 2 nonlinear + linear form",
            "up 2 near-linear",   "up 2 near-linear + Chebyshev II",   "up 2 near-linear + linear form"};
        constexpr std::array<std::array<double, 4>, 4> half_band_multiplies = {
            {{{4, 4, 4, 8}}, {{5, 7, 8, 19}}, {{2, 2, 2, 4}}, {{2.5, 3.5, 4, 9.5}}}};
        constexpr std::array<std::array<double, 4>, 12> nominal   = {{
            {{1.2666, 1.1996, 1.1568, 2.0824}},
            {{1.7558, 1.7349, 1.5954, 2.4639}},
            {{15.7666, 25.6996, 29.6568, 37.5824}},
            {{5, 7, 8, 19}},
            {{5.7461, 7.5353, 8.4387, 19.6370}},
            {{23.5, 31.5, 36.5, 69.5}},
            {{2.5332, 2.3993, 2.3136, 4.1649}},
            {{3.5117, 3.4698, 3.1909, 4.9278}},
            {{31.5332, 51.3993, 59.3136, 75.1649}},
            {{10, 14, 16, 38}},
            {{11.4921, 15.0705, 16.8773, 39.2740}},
            {{47, 63, 73, 139}},
        }};
        constexpr std::array<std::array<double, 4>, 12> deviation = {{
            {{0.8406, 1.2803, 1.6133, 3.8764}},
            {{2.6843, 5.7880, 7.0324, 10.6321}},
            {{0.8406, 1.2803, 1.6133, 3.8764}},
            {{0.0078, 0.0087, 0.0134, 0.0002}},
            {{3.3794, 4.5165, 5.4325, 14.0711}},
            {{0.0078, 0.0087, 0.0134, 0.0002}},
            {{1.6813, 2.5605, 3.2266, 7.7528}},
            {{5.3686, 11.5761, 14.0648, 21.2643}},
            {{1.6813, 2.5605, 3.2266, 7.7528}},
            {{0.0157, 0.0175, 0.0268, 0.0005}},
            {{6.7588, 9.0330, 10.8650, 28.1421}},
            {{0.0157, 0.0175, 0.0268, 0.0005}},
        }};
        for (std::size_t row = 0; row < 12; ++row) {
            std::printf("[ measured ] %s:", rows[row]);
            for (std::size_t i = 0; i < 4; ++i) {
                const offering& o = table[i][row];
                std::printf(" %s %.4f (+%.4f) frames;", names[i], o.nominal, o.deviation);
                EXPECT_EQ(o.multiplies, half_band_multiplies[row / 3][i]) << rows[row] << " " << names[i];
                EXPECT_NEAR(o.nominal, nominal[row][i], 0.0005) << rows[row] << " " << names[i];
                EXPECT_NEAR(o.deviation, deviation[row][i], 0.0005) << rows[row] << " " << names[i];
            }
            std::printf("\n");
        }
        // The linear form adds an exact delay: with the near-linear variant the nominal is the
        // delay path plus (N - 1) / 2, exactly.
        EXPECT_EQ(table[1][5].nominal, 7.0 + 24.5);
        EXPECT_EQ(table[1][11].nominal, 14.0 + 49.0);
        // In Q15 the linear form's rows are two taps longer at super_economy and balanced, so the
        // chain's latency is a frame more going down and two going up; economy's and transparent's
        // are the double rows'. SampleRateTap's Q15 table, where it has the linear form: the
        // nominal to 0.0005, the deviation and the half-band's multiplies the double table's.
        const std::array<std::array<offering, 12>, 4> q15 = {
            {column<catenae::q15, catenae::super_economy>(), column<catenae::q15, catenae::economy>(),
             column<catenae::q15, catenae::balanced>(), column<catenae::q15, catenae::transparent>()}};
        constexpr std::array<std::size_t, 4>           linear_rows = {2, 5, 8, 11};
        constexpr std::array<std::array<double, 4>, 4> nominal_q15 = {{
            {{16.7666, 25.6996, 30.6568, 37.5824}},
            {{24.5, 31.5, 37.5, 69.5}},
            {{33.5332, 51.3993, 61.3136, 75.1649}},
            {{49, 63, 75, 139}},
        }};
        for (std::size_t k = 0; k < 4; ++k) {
            const std::size_t row = linear_rows[k];
            std::printf("[ measured ] Q15 %s:", rows[row]);
            for (std::size_t i = 0; i < 4; ++i) {
                const offering& o = q15[i][row];
                std::printf(" %s %.4f (+%.4f) frames;", names[i], o.nominal, o.deviation);
                EXPECT_EQ(o.multiplies, half_band_multiplies[row / 3][i]) << "Q15 " << rows[row] << " " << names[i];
                EXPECT_NEAR(o.nominal, nominal_q15[k][i], 0.0005) << "Q15 " << rows[row] << " " << names[i];
                EXPECT_NEAR(o.deviation, table[i][row].deviation, 1e-6) << "Q15 " << rows[row] << " " << names[i];
            }
            std::printf("\n");
        }
    }

} // namespace
