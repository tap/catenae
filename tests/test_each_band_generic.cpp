/// @file test_each_band_generic.cpp
/// @brief The generic harness over the holder of bands (include/catenae/each_band.h): one to eight
/// bands of unlike stages, aligned either way, in every format, and what a band may be.
//
// Copyright 2026 Timothy Place

#include <cstddef>
#include <tuple>
#include <type_traits>
#include <utility>

#include <gtest/gtest.h>

#include "catenae/biquad.h"
#include "catenae/delay.h"
#include "catenae/fft_fir.h"
#include "catenae/named.h"
#include "catenae/resample.h"
#include "catenae/steady.h"
#include "catenae_fixtures/backed.h"
#include "catenae_fixtures/controlled.h"
#include "catenae_fixtures/stages.h"
#include "catenae_test/harness.h"
#include "each_band_support.h"
#include "fft_fir_tables.h"

namespace {

    using catenae::delay;
    using catenae::each_band;
    using catenae::each_band_by_caller;
    using catenae::operator|;
    using each_band_support::level;
    using each_band_support::matrix;

    /// The four generic checks, and that what they check is a configuration that runs frame by frame.
    template <typename Stage>
    void generic(const Stage& stage, bool exact) {
        using traits = catenae::stage_traits<Stage>;
        static_assert(traits::is_frame_synchronous && traits::input_group == 1, "frame by frame");
        static_assert(std::is_trivially_copyable<Stage>::value, "a configuration");
        crossover_support::meets_the_contract(stage, exact);
    }

    template <typename S, std::size_t Ch>
    catenae::biquad<S, Ch> low_pass() {
        return catenae::biquad<S, Ch>::from_spec(catenae::biquad_spec{}.with_frequency(0.02)).value();
    }

    /// Band I: a gain, a delay, a filter, a chain of a filter and a delay, a matrix.
    template <typename S, std::size_t Ch, std::size_t I>
    auto band() {
        if constexpr (I % 5 == 0) {
            return level<S, Ch>(0.5);
        }
        else if constexpr (I % 5 == 1) {
            return delay<S, Ch, 3 + I>{};
        }
        else if constexpr (I % 5 == 2) {
            return low_pass<S, Ch>();
        }
        else if constexpr (I % 5 == 3) {
            return low_pass<S, Ch>() | delay<S, Ch, 9>{};
        }
        else {
            return matrix<S, Ch, Ch>();
        }
    }

    /// The same without the filters: every latency exact.
    template <typename S, std::size_t Ch, std::size_t I>
    auto exact_band() {
        if constexpr (I % 3 == 0) {
            return level<S, Ch>(0.5);
        }
        else if constexpr (I % 3 == 1) {
            return delay<S, Ch, 3 + I>{};
        }
        else {
            return matrix<S, Ch, Ch>() | delay<S, Ch, 21>{};
        }
    }

    template <typename S, std::size_t Ch, std::size_t... I>
    void both(std::index_sequence<I...>) {
        SCOPED_TRACE(::testing::Message() << sizeof...(I) << " bands of " << Ch);
        generic(each_band{exact_band<S, Ch, I>()...}, true);
        generic(each_band_by_caller{band<S, Ch, I>()...}, false);
    }

    template <typename S>
    class each_band_generic : public ::testing::Test {};

    using formats = ::testing::Types<float, double, catenae::q15, catenae::q31, catenae::q4_27>;
    TYPED_TEST_SUITE(each_band_generic, formats, );

    // @relation(CAT-EACH-BAND-002, CAT-EACH-BAND-007, scope=function)
    TYPED_TEST(each_band_generic, FromOneToEightBands) {
        both<TypeParam, 1>(std::make_index_sequence<1>{});
        both<TypeParam, 1>(std::make_index_sequence<2>{});
        both<TypeParam, 2>(std::make_index_sequence<3>{});
        both<TypeParam, 1>(std::make_index_sequence<8>{});
    }

    // Bands that change their channel counts, and a holder in a band.
    // @relation(CAT-EACH-BAND-002, scope=function)
    TEST(each_band_generic, BandsOfUnlikeWidthsAndAHolderInABand) {
        generic(each_band{matrix<float, 1, 2>(), matrix<float, 2, 1>(), level<float, 1>(0.5)}, true);
        generic(each_band{level<float, 1>(0.5), each_band{delay<float, 1, 7>{}, level<float, 2>(0.5)}}, true);
    }

    // At a ratio: by the caller the toys' half frame, by type the library's own.
    // @relation(CAT-EACH-BAND-002, scope=function)
    TEST(each_band_generic, AtARatio) {
        generic(each_band_by_caller{catenae_fixtures::up2_toy<1>{}, catenae_fixtures::up2_toy<2>{}}, true);
        generic(each_band{catenae::up2<float, 1>{}, catenae::up2<float, 1>{} | delay<float, 1, 5>{}}, true);
    }

    // Two bands with a backing, each filled with the harness's byte before the reset.
    // @relation(CAT-EACH-BAND-007, CAT-EACH-BAND-011, scope=function)
    TEST(each_band_generic, BandsWithBackings) {
        struct near;
        struct far;
        using lag = catenae_fixtures::lagged<float, 2>;
        generic(each_band_by_caller{catenae::name<near>(lag({30, 100})), level<float, 1>(0.5),
                                    catenae::name<far>(lag({5, 400}))},
                false);
    }

    // A bursting stage is a band inside a `steady`, whose exact latency the bands beside it wait for: a
    // fixture's segments, and an FFT FIR's hops of 256 frames.
    // @relation(CAT-EACH-BAND-004, CAT-EACH-BAND-007, scope=function)
    TEST(each_band_generic, ASegmentedStageMadeSteady) {
        generic(each_band{level<float, 1>(0.5), catenae::steady{catenae_fixtures::segmented_stage<1, 32>{}}}, true);

        const catenae::fft_fir<float, 2, 255> fir(example::long_lowpass_fft);
        const auto                            stage = each_band{level<float, 2>(0.5), catenae::steady{fir}};
        using stage_t                               = std::remove_const_t<decltype(stage)>;
        static_assert(stage_t::exact_latency.up == decltype(catenae::steady{fir})::exact_latency.up
                          && stage_t::exact_latency.up > 127,
                      "the segmented stage's, and the frames it is primed with");
        static_assert(sizeof(stage_t::state::lines) == stage_t::exact_latency.up * 2 * sizeof(float),
                      "the gain waits for all of it");
        generic(stage, true);
    }

    // An event in a band is exact at the frame the call is split at, whatever runs beside it and however
    // long it waits.
    // @relation(CAT-EACH-BAND-009, scope=function)
    TEST(each_band_generic, AnEventInABandThatWaits) {
        struct struck;
        using env          = catenae_fixtures::envelope<2>;
        const auto stage   = each_band{delay<float, 1, 40>{}, catenae::name<struck>(env{})};
        using stage_t      = std::remove_const_t<decltype(stage)>;
        const auto trigger = [](const stage_t& s, stage_t::state& st) {
            s.stage<struck>().trigger(stage_t::stage_state<struck>(st));
        };
        generic(stage, true);
        EXPECT_TRUE(catenae_test::events_are_exact_at_a_split(stage, std::make_tuple(trigger)));
    }

} // namespace
