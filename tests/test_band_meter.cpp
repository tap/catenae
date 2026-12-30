/// @file test_band_meter.cpp
/// @brief The band meter as an analyzer and under a tap: what a type of it is, its levels against its
/// bank's own output weighted by the card's formula, the pins, a level at the foot of the format, a
/// design set, the time constants and the coefficients it takes, a table across threads, and the audit
/// level's check (include/catenae/band_meter.h).
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "band_meter_fingerprints.h"
#include "band_meter_support.h"
#include "catenae/analyzer_traits.h"
#include "catenae/chain.h"
#include "catenae/filter_bank.h"
#include "catenae/gain.h"
#include "catenae/mailbox.h"
#include "catenae/steady.h"
#include "catenae/tap.h"
#include "catenae_test/analyzer_harness.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/floating_point.h"
#include "catenae_test/harness.h"
#include "filter_bank_support.h"
#include "third_octaves.h"

namespace {

    using band_meter_support::band_meter;
    using band_meter_support::band_meter_design;
    using band_meter_support::band_meter_spec;
    using band_meter_support::meter_channels;
    using band_meter_support::meter_rig;
    using band_meter_support::tone_of;
    using filter_bank_support::band_fit;
    using filter_bank_support::band_section;
    using filter_bank_support::bits_of;
    using filter_bank_support::differing;
    using filter_bank_support::filter_bank;
    using filter_bank_support::filter_bank_table;
    using filter_bank_support::noise_of;
    using filter_bank_support::octaves;
    using filter_bank_support::one_band;
    using filter_bank_support::place;
    using filter_bank_support::spec_at;
    using filter_bank_support::third_octaves;

    template <typename S>
    class band_meters : public ::testing::Test {};
    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(band_meters, formats, );


    // --- What it is ------------------------------------------------------------------------------

    /// What any shape of meter promises by its type.
    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Sections, std::size_t Hop,
              meter_channels Channels>
    constexpr bool is_a_meter() {
        using meter                     = band_meter<S, Ch, Bands, Sections, Hop, Channels>;
        using traits                    = catenae::analyzer_traits<meter>;
        using design                    = typename meter::design_type;
        using tapped                    = catenae::tap<Ch, meter>;
        constexpr std::size_t the_lanes = Channels == meter_channels::each ? Ch : 1;
        constexpr bool        views     = catenae::holds_view<catenae::filter_bank_design<S, Bands, Sections>>::value;
        static_assert(traits::opted_in && traits::rests_at_zero, "an analyzer, at rest at zero");
        static_assert(std::is_same<typename meter::input_port, catenae::port<S, Ch>>::value, "what it reads");
        static_assert(meter::hop_frames == Hop && meter::window_frames == Hop, "a result every hop");
        static_assert(meter::lanes == the_lanes, "a level a channel, or one of them all");
        static_assert(std::is_same<typename meter::result_type, std::array<S, Bands * the_lanes>>::value, "a result");
        static_assert(std::is_same<typename meter::reading_type, S>::value, "a reading in dB");
        static_assert(sizeof(typename meter::state)
                          == sizeof(S) * (2 * Bands * Sections * Ch + Bands * Ch + Bands * the_lanes)
                                 + 2 * sizeof(std::uint32_t),
                      "two values a section, a level, the result and two counts");
        static_assert(std::is_same<design, band_meter_design<S, Bands, Sections>>::value, "configured by its design");
        static_assert(std::is_same<typename design::bank_type, catenae::filter_bank_design<S, Bands, Sections>>::value,
                      "the static bank's");
        static_assert(sizeof(tapped) <= catenae::max_configuration_bytes, "within a configuration");
        static_assert(std::is_trivially_copyable<tapped>::value, "storage");
        static_assert(catenae::holds_view<meter>::value == views && catenae::holds_view<design>::value == views,
                      "a view says so");
        static_assert(catenae::stage_traits<tapped>::opted_in, "a stage under a tap");
        static_assert(std::is_same<typename tapped::design_type, design>::value, "whose design is the meter's");
        return true;
    }

    // @relation(CAT-BAND-METER-001, CAT-BAND-METER-007, scope=function)
    TYPED_TEST(band_meters, WhatAMeterIs) {
        using sample = TypeParam;
        static_assert(is_a_meter<sample, 1, 1, 1, 1, meter_channels::each>(), "one band, a result a frame");
        static_assert(is_a_meter<sample, 2, 10, 1, 480, meter_channels::each>(), "ten octaves");
        static_assert(is_a_meter<sample, 2, 10, 1, 480, meter_channels::summed>(), "their channels summed");
        static_assert(is_a_meter<sample, 3, 12, 1, 7, meter_channels::summed>(), "the most double holds by value");
        static_assert(is_a_meter<sample, 1, 24, 1, 64, meter_channels::each>(), "the most float does");
        static_assert(is_a_meter<sample, 2, 31, 3, 480, meter_channels::each>(), "a third-octave analyzer");
        static_assert(is_a_meter<sample, 1, 31, 4, std::size_t{1} << 31U, meter_channels::each>(), "the longest hop");
        static_assert(std::is_same<band_meter<sample, 2, 10>, band_meter<sample, 2, 10, 1, 480>>::value
                          && band_meter<sample, 2, 10>::channels == meter_channels::each,
                      "one section, 480 frames and a level a channel, where none is written");
        static_assert(std::is_same<band_meter_design<sample, 10>, band_meter_design<sample, 10, 1>>::value,
                      "as a bank");
        static_assert(std::is_same<typename band_meter_design<sample, 10>::real, sample>::value
                          && std::is_same<typename band_meter_spec<sample, 10>::real, sample>::value,
                      "designed in its own type");
        SUCCEED();
    }

    /// Whether what holds a tap of `Meter` holds a view where the meter does.
    template <typename Meter, bool Views>
    constexpr bool a_tap_says() {
        using tapped = catenae::tap<Meter::input_port::channels, Meter>;
        using path =
            decltype(std::declval<catenae::gain<typename Meter::input_port::format, 2>>() | std::declval<tapped>());
        static_assert(catenae::holds_view<tapped>::value == Views, "a tap as its analyzer");
        static_assert(catenae::holds_view<const tapped>::value == Views, "read of a const one");
        static_assert(catenae::holds_view<path>::value == Views, "and a chain that holds the tap");
        static_assert(catenae::holds_view<catenae::steady<tapped>>::value == Views, "and steady over it");
        return true;
    }

    // A tap of a meter past 512 bytes crosses no mailbox (tests/compile_fail/band_meter_mailbox_of_a_tap.cpp).
    //
    // @relation(CAT-TAP-008, CAT-TABLE-VIEW-003, CAT-BAND-METER-007, scope=function)
    TYPED_TEST(band_meters, ATapHoldsAViewWhereItsMeterDoes) {
        using sample = TypeParam;
        static_assert(a_tap_says<band_meter<sample, 2, 10>, false>(), "held by value");
        static_assert(a_tap_says<band_meter<sample, 2, 31, 3>, true>(), "a view");
        // One held by value crosses, and so does its design.
        using tapped = catenae::tap<2, band_meter<sample, 2, 10>>;
        static catenae::mailbox<tapped> box;
        box.reset();
        const auto made = band_meter<sample, 2, 10>::from_spec({octaves<sample>(), sample{600}});
        ASSERT_TRUE(made.has_value());
        box.post(tapped(*made));
        ASSERT_TRUE(box.take([&made](const tapped& got) noexcept {
            EXPECT_EQ(bits_of(got.design().coefficient()), bits_of(made->design().coefficient()));
        }));
    }

    // @relation(CAT-BAND-METER-001, CAT-BAND-METER-003, scope=function)
    TYPED_TEST(band_meters, MeetsTheAnalyzersContractAndATapsOfIt) {
        using sample     = TypeParam;
        const auto meets = [](const auto& meter) {
            EXPECT_TRUE(catenae_test::results_ignore_storage(meter));
            EXPECT_TRUE(catenae_test::results_complete_each_hop(meter));
            EXPECT_TRUE(catenae_test::reading_changes_nothing(meter));
            EXPECT_TRUE(catenae_test::splitting_gives_the_same_results(meter));
            const catenae::tap tapped{meter};
            EXPECT_TRUE(catenae_test::reset_ignores_storage(tapped));
            EXPECT_TRUE(catenae_test::counts_are_exact(tapped));
            EXPECT_TRUE(catenae_test::arrival_numbers_hold(tapped, true));
            EXPECT_TRUE(catenae_test::splitting_is_bit_exact(tapped));
        };
        meter_rig<band_meter<sample, 2, 10, 1, 48>> held({octaves<sample>(), sample{600}});
        meets(held.meter());
        meter_rig<band_meter<sample, 2, 10, 1, 48, meter_channels::summed>> summed({octaves<sample>(), sample{600}});
        meets(summed.meter());
        meter_rig<band_meter<sample, 1, 31, 3, 32>> viewed({third_octaves<sample>(), sample{600}});
        meets(viewed.meter());
    }


    // --- Its levels ------------------------------------------------------------------------------

    /// A shape and what a level is of it: its bank's own output, frame by frame, weighted here by the
    /// card's formula, a second design taken up in mid hop.
    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Sections, std::size_t Hop,
              meter_channels Channels>
    void are_the_banks_bands(const catenae::filter_bank_spec<S, Bands>& first,
                             const catenae::filter_bank_spec<S, Bands>& second) {
        using meter_t = band_meter<S, Ch, Bands, Sections, Hop, Channels>;
        using bank_t  = filter_bank<S, Ch, Bands, Sections>;
        meter_rig<meter_t> mine({first, S(600)});
        meter_rig<meter_t> next({second, S(4800)}); // the second design, over a table of its own

        const std::size_t    frames = Hop * 24;
        const std::size_t    change = Hop * 15 + Hop / 3;
        const std::vector<S> in     = noise_of<S>(frames * Ch, 37);

        filter_bank_support::rig<bank_t> bank(mine.meter().design().bank());
        std::vector<S>                   bands(frames * Bands * Ch);
        bank.run(in.data(), change, bands.data());
        bank.set(next.meter().design().bank());
        bank.run(in.data() + change * Ch, frames - change, bands.data() + change * Bands * Ch);

        std::vector<typename meter_t::result_type> want;
        std::array<S, Bands * Ch>                  level{};
        for (std::size_t f = 0; f < frames; ++f) {
            const S a = f < change ? mine.meter().design().coefficient() : next.meter().design().coefficient();
            for (std::size_t i = 0; i < level.size(); ++i) {
                const S y = bands[f * Bands * Ch + i];
                level[i] += (y * y - level[i]) * a;
            }
            if ((f + 1) % Hop == 0) {
                typename meter_t::result_type r{};
                for (std::size_t b = 0; b < Bands; ++b) {
                    for (std::size_t c = 0; c < Ch; ++c) {
                        r[b * meter_t::lanes + c % meter_t::lanes] += level[b * Ch + c];
                    }
                }
                want.push_back(r);
            }
        }

        const auto                     original = mine.meter().design();
        const std::vector<S>           head(in.begin(), in.begin() + static_cast<std::ptrdiff_t>(change * Ch));
        const std::vector<S>           rest(in.begin() + static_cast<std::ptrdiff_t>(change * Ch), in.end());
        const std::vector<std::size_t> one_call = {Hop};
        for (const std::uint32_t seed : {1U, 2U, 3U}) {
            mine.reset();
            mine.meter().set_design(original);
            std::vector<typename meter_t::result_type> got =
                mine.results(head, seed == 1U ? one_call : catenae_test::splits(change, Hop, seed));
            mine.meter().set_design(next.meter().design());
            for (const auto& r : mine.results(rest, catenae_test::splits(frames - change, Hop, seed + 9U))) {
                got.push_back(r);
            }
            ASSERT_EQ(got.size(), want.size());
            std::size_t off = 0;
            for (std::size_t r = 0; r < got.size(); ++r) {
                off += differing(got[r], want[r]);
            }
            EXPECT_EQ(off, 0U) << Bands << " bands of " << Sections << ", " << Ch << " channels, split " << seed;
        }
    }

    // @relation(CAT-BAND-METER-002, CAT-BAND-METER-006, scope=function)
    TYPED_TEST(band_meters, ItsLevelsAreItsBanksBandsWeighted) {
        using sample = TypeParam;
        are_the_banks_bands<sample, 1, 1, 4, 5, meter_channels::each>(one_band<sample>(1000.0, 4.0, band_fit::edges),
                                                                      one_band<sample>(3000.0, 2.0, band_fit::centre));
        are_the_banks_bands<sample, 2, 10, 1, 48, meter_channels::each>(octaves<sample>(),
                                                                        spec_at<sample, 10>(place::sharp));
        are_the_banks_bands<sample, 3, 10, 2, 48, meter_channels::summed>(octaves<sample>(),
                                                                          spec_at<sample, 10>(place::down));
        are_the_banks_bands<sample, 2, 31, 3, 32, meter_channels::each>(third_octaves<sample>(),
                                                                        spec_at<sample, 31>(place::sharp));
    }

    // @relation(CAT-BAND-METER-004, scope=function)
    TYPED_TEST(band_meters, InAChainItsSignalPassesAndItsDesignIsReached) {
        using sample    = TypeParam;
        using meter_t   = band_meter<sample, 2, 10, 1, 64>;
        const auto fast = meter_t::from_spec({octaves<sample>(), sample{600}});
        const auto slow = meter_t::from_spec({octaves<sample>(), sample{4800}});
        ASSERT_TRUE(fast.has_value() && slow.has_value());
        auto path    = catenae::gain<sample, 2>{sample(0.5), 0} | catenae::tap{*fast};
        using path_t = decltype(path);
        auto memory  = std::make_unique<catenae::memory_of<path_t>>();
        path.reset(memory->state);

        const std::vector<sample> in = noise_of<sample>(64 * 20 * 2, 31);
        std::vector<sample>       halved(in.size());
        std::transform(in.begin(), in.end(), halved.begin(), [](sample v) { return v * sample(0.5); });
        meter_rig<meter_t>  alone({octaves<sample>(), sample{600}});
        std::vector<sample> out(in.size());
        for (std::size_t call = 0; call < 20; ++call) {
            if (call == 10) {
                catenae::apply_design<meter_t>(path, slow->design());
                alone.meter().set_design(slow->design());
            }
            ASSERT_EQ(path.process(*memory, catenae::span<const sample>(in.data() + call * 128, 128),
                                   catenae::span<sample>(out.data() + call * 128, 128)),
                      64U);
            alone.show(halved.data() + call * 128, 64);
            const auto& tapped = catenae::stage<meter_t>(path);
            const auto& st     = path_t::template stage_state<meter_t>(memory->state);
            ASSERT_EQ(tapped.results_ready(st), call + 1);
            EXPECT_EQ(differing(tapped.result(st), alone.latest()), 0U) << "call " << call;
        }
        EXPECT_EQ(differing(out, halved), 0U) << "the signal is the one the chain without the tap writes";
    }


    // --- The pins --------------------------------------------------------------------------------

    /// FNV-1a-64 over the values of every result, one sample word a step (a pin).
    template <typename Result>
    std::uint64_t fingerprint(const std::vector<Result>& results) {
        std::uint64_t h = 0xCBF29CE484222325ull;
        for (const Result& r : results) {
            for (const auto v : r) {
                h ^= bits_of(v);
                h *= 0x100000001B3ull;
            }
        }
        return h;
    }

    /// One pinned run, 1,024 frames from reset, a result every 32: a bank whose words are written by
    /// arithmetic alone, and a coefficient that is a power of two, then half of it from frame 520. No
    /// maths library is in it and no value of it is subnormal.
    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Sections, meter_channels Channels>
    std::uint64_t pinned() {
        using meter_t = band_meter<S, Ch, Bands, Sections, 32, Channels>;
        using bank_t  = typename meter_t::design_type::bank_type;
        std::array<band_section<S>, Bands * Sections> rows{};
        for (std::size_t i = 0; i < rows.size(); ++i) {
            const double at      = static_cast<double>(i);
            const S      g       = static_cast<S>(0.03 + 0.03125 * at);
            const S      k       = static_cast<S>(0.5 + 0.125 * static_cast<double>(i % 5));
            const auto   derived = catenae::detail::svf_derived(g, k);
            rows[i]              = {g, k, S(0.5), derived[0], derived[1]};
        }
        const bank_t         bank = bank_t::from_table(rows, {});
        const std::vector<S> in   = noise_of<S>(1024 * Ch, 73);
        meter_rig<meter_t>   mine(typename meter_t::spec_type{});
        mine.meter().set_design(meter_t::design_type::from_table(bank, S(0.0078125)));
        const std::vector<S>                       head(in.begin(), in.begin() + static_cast<std::ptrdiff_t>(520 * Ch));
        const std::vector<S>                       rest(in.begin() + static_cast<std::ptrdiff_t>(520 * Ch), in.end());
        std::vector<typename meter_t::result_type> got = mine.results(head, {32});
        mine.meter().set_design(meter_t::design_type::from_table(bank, S(0.00390625)));
        for (const auto& r : mine.results(rest, {24, 32})) {
            got.push_back(r);
        }
        EXPECT_EQ(got.size(), 32U);
        return fingerprint(got);
    }

    /// One shape in both formats, printed and held to its row.
    template <std::size_t Bands, std::size_t Sections, std::size_t Ch, meter_channels Channels>
    void holds_its_pins() {
        namespace pins         = catenae_test::band_meter_fingerprints;
        const std::string name = std::to_string(Bands) + "_bands_" + std::to_string(Sections) + "_sections_"
                                 + std::to_string(Ch) + (Channels == meter_channels::each ? "_ch_each" : "_ch_summed");
        const std::uint64_t f32 = pinned<float, Ch, Bands, Sections, Channels>();
        const std::uint64_t f64 = pinned<double, Ch, Bands, Sections, Channels>();
        std::printf("[ pin band meter ] {\"%s\", 0x%016llxull, 0x%016llxull},\n", name.c_str(),
                    static_cast<unsigned long long>(f32), static_cast<unsigned long long>(f64));
        const pins::row* row = nullptr;
        for (const pins::row& r : pins::rows) {
            if (name == r.name) {
                row = &r;
            }
        }
        if (row == nullptr) {
            ADD_FAILURE() << name << " has no pin";
            return;
        }
        EXPECT_EQ(f32, row->f32) << name << ", in float";
        EXPECT_EQ(f64, row->f64) << name << ", in double";
    }

    // @relation(CAT-BAND-METER-002, scope=function)
    TEST(band_meter_pins, ThePinsHold) {
        holds_its_pins<1, 1, 1, meter_channels::each>();
        holds_its_pins<10, 1, 2, meter_channels::each>();
        holds_its_pins<10, 1, 2, meter_channels::summed>();
        holds_its_pins<31, 3, 1, meter_channels::each>();
    }


    // --- The foot of the format ------------------------------------------------------------------

    /// What a level that falls through the smallest normal value reads, a hop at a time against seven
    /// frames at a time: a band of Q 20 at a hundredth of the rate, struck by 64 frames of its tone, which
    /// rings on for tens of thousands, under a time constant of 16. Whether this thread flushes a
    /// subnormal is asked of it.
    template <typename S>
    void falls_to_the_foot_whatever_the_split(const char* where) {
        using meter_t = band_meter<S, 1, 1, 1, 16>;
        meter_rig<meter_t> hops({{{{S(0.01)}, {S(20)}}, band_fit::centre}, S(16)});
        meter_rig<meter_t> sevens({{{{S(0.01)}, {S(20)}}, band_fit::centre}, S(16)});
        // The ring's level falls by a factor e in some 318 frames, double's exponents taking eight times
        // float's. Seven hops at a time, 112 frames, so a board holds no long signal.
        const std::size_t blocks    = std::is_same<S, float>::value ? 430 : 2860;
        const S           least     = std::numeric_limits<S>::min();
        std::size_t       results   = 0;
        std::size_t       differ    = 0;
        std::size_t       low       = 0; // above 0 and under 64 times the smallest normal value
        std::size_t       subnormal = 0; // above 0 and under that value
        S                 loudest{};
        S                 nearest = std::numeric_limits<S>::max(); // the least result above 0
        for (std::size_t block = 0; block < blocks; ++block) {
            std::vector<S> x(112, S{0});
            if (block == 0) {
                const std::vector<S> struck = tone_of<S>(0.01, 1.0, 64);
                std::copy(struck.begin(), struck.end(), x.begin());
            }
            const auto a = hops.results(x, {16});
            const auto b = sevens.results(x, {7});
            ASSERT_EQ(a.size(), 7U);
            ASSERT_EQ(b.size(), 7U);
            for (std::size_t r = 0; r < a.size(); ++r) {
                // Read by the bits, since a thread that flushes compares a subnormal as 0.
                const std::uint64_t bits = bits_of(a[r][0]);
                differ += bits != bits_of(b[r][0]) ? 1U : 0U;
                low += bits > 0 && bits < bits_of(least * S(64)) ? 1U : 0U;
                subnormal += bits > 0 && bits < bits_of(least) ? 1U : 0U;
                loudest = std::max(loudest, a[r][0]);
                nearest = bits > 0 && bits < bits_of(nearest) ? a[r][0] : nearest;
                ++results;
            }
        }
        EXPECT_GT(loudest, S(1e-3)) << where << ": the ring read";
        EXPECT_GT(low, 0U) << where << ": a level passed the foot of the format, or this says nothing";
        EXPECT_EQ(subnormal, 0U) << where << ": no result is subnormal";
        EXPECT_EQ(differ, 0U) << where << ": no result depends on the split";
        // Silence brings a level to 0 where a step of it can be subnormal, and where one is flushed to
        // where its step is the smallest normal value's: T times that.
        volatile S half    = least;
        const S    halved  = half * S(0.5);
        const bool flushes = bits_of(halved) == 0U;
        const S    stands  = hops.latest()[0];
        const S    state   = hops.state().level[0];
        std::printf("[ band meter ] foot: %s, %s: %lu results, %lu of them within 64 times the smallest normal value, "
                    "the least above 0 %.3f times it, and at the end %.2f times it\n",
                    filter_bank_support::name_of<S>(), where, filter_bank_support::count(results),
                    filter_bank_support::count(low), static_cast<double>(nearest / least),
                    static_cast<double>(stands / least));
        EXPECT_EQ(bits_of(state), bits_of(stands)) << "the level is what was read";
        if (flushes) {
            EXPECT_LT(stands, least * S(17)) << where;
        }
        else {
            // The ring falls some 5 % a hop, its ripple aside, so a level near the smallest normal value
            // was there to read.
            EXPECT_LT(nearest, least * S(1.5)) << where << ": a level is read down to the smallest normal value";
            EXPECT_EQ(bits_of(stands), 0U) << where;
        }
    }

    // On the build's own setting, and, where a thread's bits say whether a subnormal is flushed, on the
    // other: at the audit level that one is refused (WhatACallChecksAtTheAuditLevel).
    //
    // @relation(CAT-BAND-METER-003, scope=function)
    TYPED_TEST(band_meters, ALevelBelowTheSmallestNormalReadsZeroWhateverTheSplit) {
        falls_to_the_foot_whatever_the_split<TypeParam>("the build's setting");
        if constexpr (catenae::detail::k_subnormal_control<TypeParam> && !catenae::detail::k_audit_level) {
            const catenae_test::flush_to_zero_scope other(CATENAE_FLUSH_TO_ZERO == 0);
            falls_to_the_foot_whatever_the_split<TypeParam>("the other setting");
        }
    }


    // --- Its design ------------------------------------------------------------------------------

    /// Whether two numbers are one, in a constant expression.
    template <typename T>
    constexpr bool same(T a, T b) {
        return !(a < b) && !(b < a);
    }

    // @relation(CAT-BAND-METER-005, scope=function)
    TYPED_TEST(band_meters, ASpecIsABanksAndATimeConstant) {
        using sample = TypeParam;
        constexpr band_meter_spec<sample, 10> plain{};
        static_assert(same(plain.time_constant_frames, sample{6000}), "F at 48 kHz");
        constexpr auto slow = plain.with_time_constant_frames(sample{48000});
        static_assert(same(slow.time_constant_frames, sample{48000}) && same(plain.time_constant_frames, sample{6000}),
                      "a copy with it");
        const catenae::filter_bank_spec<sample, 10> bank{};
        EXPECT_EQ(differing(plain.bank.bands.centre, bank.bands.centre) + differing(plain.bank.bands.q, bank.bands.q),
                  0U);
        EXPECT_TRUE(plain.bank.fit == band_fit::edges);
        const auto moved = slow.with_bank(spec_at<sample, 10>(place::sharp));
        EXPECT_TRUE(moved.bank.fit == band_fit::centre);
        EXPECT_EQ(bits_of(moved.time_constant_frames), bits_of(sample{48000}));
        // A default spec is made, at each size of design, and is F at 48 kHz over the default bank.
        const auto made = band_meter<sample, 2, 10>::from_spec({});
        ASSERT_TRUE(made.has_value());
        const auto f = band_meter_design<sample, 10>::coefficient_of(catenae::time_weighting_fast<sample>(48000));
        const auto b = catenae::filter_bank_design<sample, 10>::from_spec({});
        ASSERT_TRUE(f.has_value() && b.has_value());
        EXPECT_EQ(bits_of(made->design().coefficient()), bits_of(*f));
        EXPECT_EQ(differing(filter_bank_support::rows_of(made->design().bank()), filter_bank_support::rows_of(*b)), 0U);
        std::array<band_section<sample>, 93> rows{};
        const auto                           large = band_meter<sample, 1, 31, 3>::from_spec({}, rows);
        ASSERT_TRUE(large.has_value());
        EXPECT_EQ(large->design().bank().data(), rows.data()) << "a view of the caller's table";
    }

    // @relation(CAT-BAND-METER-005, scope=function)
    TEST(band_meter_times, FAndSAreAnEighthAndAWholeSecond) {
        static_assert(same(catenae::time_weighting_fast<float>(48000), 6000.0F), "0.125 s");
        static_assert(same(catenae::time_weighting_slow<float>(48000), 48000.0F), "1 s");
        static_assert(same(catenae::time_weighting_fast<double>(44100.0), 5512.5), "of any rate, a whole frame or not");
        static_assert(same(catenae::time_weighting_slow<double>(44100.0F), 44100.0), "and of any type of number");
        static_assert(std::is_same<decltype(catenae::time_weighting_fast<float>(48000.0)), float>::value, "in S");
        SUCCEED();
    }

    /// The status of a time constant, both by itself and in a spec whose bank would be refused too: 0 where
    /// it is taken.
    template <typename S>
    int status_of(S frames) {
        using design           = band_meter_design<S, 10>;
        const auto alone       = design::coefficient_of(frames);
        const int  why         = alone.has_value() ? 0 : static_cast<int>(alone.error());
        const auto made        = design::from_spec({octaves<S>(), frames});
        const int  why_of_spec = made.has_value() ? 0 : static_cast<int>(made.error());
        EXPECT_EQ(why, why_of_spec) << static_cast<double>(frames);
        return why;
    }

    // @relation(CAT-BAND-METER-008, scope=function)
    TYPED_TEST(band_meters, ATimeConstantIsAFrameToTheLongest) {
        using sample             = TypeParam;
        using design             = band_meter_design<sample, 10>;
        using limits             = std::numeric_limits<sample>;
        constexpr int    invalid = static_cast<int>(catenae::status::invalid_argument);
        constexpr int    past    = static_cast<int>(catenae::status::out_of_range);
        constexpr sample most    = design::longest_time_constant_frames;
        constexpr double digit   = std::is_same<sample, float>::value ? 1048576.0 : 562949953421312.0;
        static_assert(same(static_cast<double>(most), digit), "2^20 frames in float and 2^49 in double");
        for (const sample none : {sample{0}, -sample{0}, -sample{5}, -limits::min(), limits::infinity(),
                                  -limits::infinity(), limits::quiet_NaN()}) {
            EXPECT_EQ(status_of(none), invalid) << static_cast<double>(none);
        }
        for (const sample far : {sample(0.5), std::nextafter(sample{1}, sample{0}), limits::min(),
                                 std::nextafter(most, limits::max()), most * 2, limits::max()}) {
            EXPECT_EQ(status_of(far), past) << static_cast<double>(far);
        }
        // Each length a caller may have, from a frame to the longest, and its coefficient taken back by
        // from_table(), at both ends among them.
        const auto bank = catenae::filter_bank_design<sample, 10>::from_spec(octaves<sample>());
        ASSERT_TRUE(bank.has_value());
        double worst = 0.0;
        for (sample frames : {sample{1}, std::nextafter(sample{1}, sample{2}), sample(1.5), sample{16}, sample{6000},
                              sample(5512.5), sample{48000}, sample{192000}, std::nextafter(most, sample{0}), most}) {
            ASSERT_EQ(status_of(frames), 0) << static_cast<double>(frames);
            const sample a = *design::coefficient_of(frames);
            CATENAE_EXPECT_NO_CHECK(EXPECT_EQ(bits_of(design::from_table(*bank, a).coefficient()), bits_of(a)));
            const long double want = -std::expm1(-1.0L / static_cast<long double>(frames));
            worst = std::max(worst, static_cast<double>(std::fabs(static_cast<long double>(a) / want - 1.0L)));
        }
        EXPECT_LT(worst, 2.0 * static_cast<double>(limits::epsilon())) << "1 - exp(-1 / T)";
    }

    // @relation(CAT-BAND-METER-008, scope=function)
    TYPED_TEST(band_meters, ARefusedSpecIsTheTimeConstantsFirstAndLeavesTheTable) {
        using sample        = TypeParam;
        using design        = band_meter_design<sample, 31, 3>;
        auto no_bank        = third_octaves<sample>();
        no_bank.bands.q[30] = -sample{1}; // invalid_argument, the last band asked
        const sample                         kept(7);
        std::array<band_section<sample>, 93> rows{};
        rows.fill({kept, kept, kept, kept, kept});
        const std::array<band_section<sample>, 93> before = rows;
        const auto refused = [&rows](const catenae::filter_bank_spec<sample, 31>& bank, sample frames) -> int {
            const auto made = design::from_spec({bank, frames}, rows);
            return made.has_value() ? 0 : static_cast<int>(made.error());
        };
        EXPECT_EQ(refused(no_bank, sample{6000}), static_cast<int>(catenae::status::invalid_argument)) << "the bank's";
        EXPECT_EQ(refused(no_bank, sample(0.5)), static_cast<int>(catenae::status::out_of_range))
            << "the time constant's before the bank's";
        EXPECT_EQ(refused(third_octaves<sample>(), sample{0}), static_cast<int>(catenae::status::invalid_argument));
        EXPECT_EQ(differing(rows, before), 0U) << "nothing was written";
        // A small design's bank is refused the same way.
        auto small            = octaves<sample>();
        small.bands.centre[9] = sample(0.6);
        const auto none       = band_meter<sample, 1, 10>::from_spec({small, sample{6000}});
        ASSERT_FALSE(none.has_value());
        EXPECT_EQ(static_cast<int>(none.error()), static_cast<int>(catenae::status::out_of_range));
        const auto same = catenae::filter_bank_design<sample, 10>::from_spec(small);
        ASSERT_FALSE(same.has_value());
        EXPECT_EQ(static_cast<int>(none.error()), static_cast<int>(same.error()));
    }

    // @relation(CAT-BAND-METER-009, scope=function)
    TYPED_TEST(band_meters, ACoefficientNoTimeConstantHasIsRejected) {
        using sample    = TypeParam;
        using design    = band_meter_design<sample, 10>;
        using limits    = std::numeric_limits<sample>;
        const auto bank = catenae::filter_bank_design<sample, 10>::from_spec({});
        ASSERT_TRUE(bank.has_value());
        const sample one    = *design::coefficient_of(sample{1});
        const sample last   = *design::coefficient_of(design::longest_time_constant_frames);
        const sample digits = limits::epsilon();
        // Four epsilons are allowed past either end, for another maths library's rounding: at the long end
        // the coefficient of half a frame more than the longest, so one frame more is refused.
        const sample apart = last * last;
        for (const sample bad : {sample{0}, -one, one * (1 + 7 * digits), sample(0.64), sample{1}, sample(1.5),
                                 limits::infinity(), limits::quiet_NaN(), last * (1 - 7 * digits), last - apart,
                                 last / 2, limits::min(), -limits::infinity()}) {
            CATENAE_EXPECT_CHECK(catenae::check::table_rejected, static_cast<void>(design::from_table(*bank, bad)));
        }
        for (const sample good : {one, one * (1 + 2 * digits), last, last * (1 - 2 * digits), sample(0.001)}) {
            CATENAE_EXPECT_NO_CHECK(static_cast<void>(design::from_table(*bank, good)));
        }
    }

    /// The analyzer of the example's table, a constant: 31 third-octaves of three sections, its
    /// coefficient the F weighting's at 48 kHz by its series.
    constexpr float k_fast = (1.0F / 6000.0F) * (1.0F - (1.0F / 12000.0F));
    constexpr auto  k_analyzer =
        band_meter<float, 1, 31, 3>(band_meter_design<float, 31, 3>::from_table(example::third_octaves_design, k_fast));

    // @relation(CAT-BAND-METER-006, CAT-BAND-METER-009, scope=function)
    TEST(band_meter_table, AnAnalyzerFromATableIsAConstantAndAWeightingChangesWithNoBandDesigned) {
        static_assert(k_analyzer.design().bank().data() == example::third_octaves_sections.data(),
                      "a view of the table");
        const auto fast = band_meter_design<float, 31, 3>::coefficient_of(6000.0F);
        const auto slow = band_meter_design<float, 31, 3>::coefficient_of(48000.0F);
        ASSERT_TRUE(fast.has_value() && slow.has_value());
        EXPECT_NEAR(static_cast<double>(k_analyzer.design().coefficient() / *fast), 1.0, 2e-7);
        auto meter = k_analyzer;
        meter.set_design(band_meter_design<float, 31, 3>::from_table(meter.design().bank(), *slow));
        EXPECT_EQ(meter.design().bank().data(), example::third_octaves_sections.data()) << "the bank is the one it had";
        EXPECT_EQ(bits_of(meter.design().coefficient()), bits_of(*slow));
    }

    // The guide's analyzer (examples/third_octaves.h) holds the two weightings' coefficients as numbers;
    // another maths library may round the designer's to the next float.
    //
    // @relation(CAT-BAND-METER-005, CAT-BAND-METER-008, scope=function)
    TEST(band_meter_table, TheExamplesWeightingsAreTheDesigners) {
        using design          = example::third_octaves_t::design_type;
        const auto within_one = [](float held, float made) { return std::fabs(held - made) <= made * 1.2e-7F; };
        const auto fast       = design::coefficient_of(catenae::time_weighting_fast<float>(48000));
        const auto slow       = design::coefficient_of(catenae::time_weighting_slow<float>(48000));
        ASSERT_TRUE(fast.has_value() && slow.has_value());
        EXPECT_TRUE(within_one(example::fast_48k, *fast)) << *fast;
        EXPECT_TRUE(within_one(example::slow_48k, *slow)) << *slow;
        const auto& shipped = example::analyzer.stage<example::third_octaves_t>().design();
        EXPECT_EQ(bits_of(shipped.coefficient()), bits_of(example::fast_48k));
        EXPECT_EQ(shipped.bank().data(), example::third_octaves_sections.data());
    }

    /// What crosses to the audio thread where a meter's design views: its bank's table and the coefficient.
    struct meter_message {
        filter_bank_table<float, 31, 3> table;
        float                           coefficient;
    };

    // @relation(CAT-BAND-METER-007, scope=function)
    TEST(band_meter_table, ATableAndItsCoefficientCrossAMailboxAndTheDesignIsMadeThere) {
        using meter_t  = band_meter<float, 1, 31, 3, 32>;
        using design_t = meter_t::design_type;
        static_assert(!catenae::holds_view<meter_message>::value && catenae::holds_view<design_t>::value,
                      "the message owns what it carries, and the design does not");
        static filter_bank_table<float, 31, 3> kept{};
        static catenae::mailbox<meter_message> box;
        kept = filter_bank_support::table_of<3>(third_octaves<float>());
        box.reset();
        const auto slow = design_t::coefficient_of(4800.0F);
        ASSERT_TRUE(slow.has_value());
        const auto second = spec_at<float, 31>(place::sharp);
        box.post({filter_bank_support::table_of<3>(second), *slow});

        meter_rig<meter_t> mine({third_octaves<float>(), 600.0F});
        const float        fast = mine.meter().design().coefficient();
        mine.meter().set_design(
            design_t::from_table(design_t::bank_type::from_table(kept.sections, kept.numbers), fast));
        meter_rig<meter_t>       want({third_octaves<float>(), 600.0F});
        const std::vector<float> x = noise_of<float>(320, 23);
        mine.show(x);
        want.show(x);
        EXPECT_EQ(differing(mine.latest(), want.latest()), 0U);
        ASSERT_TRUE(box.take([&mine](const meter_message& next) noexcept {
            kept = next.table;
            mine.meter().set_design(
                design_t::from_table(design_t::bank_type::from_table(kept.sections, kept.numbers), next.coefficient));
        }));
        meter_rig<meter_t> other({second, 4800.0F});
        want.meter().set_design(other.meter().design());
        mine.show(x);
        want.show(x);
        EXPECT_EQ(differing(mine.latest(), want.latest()), 0U);
    }


    // --- What it reads in decibels, what it links and what it checks -----------------------------

    // @relation(CAT-BAND-METER-010, scope=function)
    TYPED_TEST(band_meters, DecibelsAreOfAMeanSquare) {
        using sample  = TypeParam;
        using meter_t = band_meter<sample, 1, 10>;
        static_assert(std::is_same<decltype(meter_t::decibels(sample{1})), sample>::value, "in S");
        EXPECT_EQ(bits_of(meter_t::decibels(sample{1})), bits_of(sample{0}));
        EXPECT_NEAR(static_cast<double>(meter_t::decibels(sample(0.5))), -3.0102999566398120, 1e-6);
        EXPECT_NEAR(static_cast<double>(meter_t::decibels(sample(1e-6))), -60.0, 1e-5);
        EXPECT_NEAR(static_cast<double>(meter_t::decibels(sample{100})), 20.0, 1e-6);
        EXPECT_TRUE(std::isinf(meter_t::decibels(sample{0})) && meter_t::decibels(sample{0}) < sample{0});
    }

    // What a float image computes in, by type; that it links no software double is the link gate's
    // (link_gate.FilterBankImageHasNoSoftwareDouble, link_gate.FilterBankDesignerHasNoSoftwareDouble),
    // and that an analyze() calls no maths library, in float or in double, is too
    // (link_gate.FilterBankAudioPathLinksNoMathsLibrary, link_gate.FilterBankDoublePathLinksNoMathsLibrary).
    //
    // @relation(CAT-BAND-METER-011, scope=function)
    TEST(band_meter_types, AFloatMeterIsFloatThroughout) {
        using meter_t = band_meter<float, 1, 10>;
        static_assert(std::is_same<meter_t::spec_type::real, float>::value, "a float spec");
        static_assert(std::is_same<decltype(meter_t::spec_type{}.time_constant_frames), float>::value, "its time");
        static_assert(std::is_same<decltype(catenae::detail::band_meter_coefficient(1.0F)), float>::value, "designer");
        static_assert(std::is_same<decltype(meter_t::decibels(1.0F)), float>::value, "its reading");
        static_assert(std::is_same<decltype(std::declval<meter_t::design_type>().coefficient()), float>::value, "a");
        SUCCEED();
    }

    // @relation(CAT-BAND-METER-012, scope=function)
    TYPED_TEST(band_meters, WhatACallChecksAtTheAuditLevel) {
        using sample  = TypeParam;
        using meter_t = band_meter<sample, 2, 10, 1, 4>;
        meter_rig<meter_t>        mine({octaves<sample>(), sample{600}});
        const std::vector<sample> in = noise_of<sample>(8 * 2, 3);
        if constexpr (catenae::detail::k_subnormal_control<sample>) {
            const catenae_test::flush_to_zero_scope other(CATENAE_FLUSH_TO_ZERO == 0);
            if constexpr (catenae::detail::k_audit_level) {
                CATENAE_EXPECT_CHECK(catenae::check::flush_to_zero, mine.show(in));
                EXPECT_EQ(mine.meter().results_ready(mine.state()), 0U) << "nothing was analyzed";
            }
            else {
                CATENAE_EXPECT_NO_CHECK(mine.show(in)); // at the boundary level nothing is read
            }
        }
        CATENAE_EXPECT_NO_CHECK(mine.show(in)); // the battery's setting is the build's
    }

} // namespace
