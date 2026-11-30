/// @file test_bridge_reference.cpp
/// @brief bridge against SampleRateTap's converter (CAT-BRIDGE-005): each direction at every
/// profile from rest over the fingerprints' input, then its flush.
// Copyright 2026 Timothy Place and the catenae contributors
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <vector>

#include <gtest/gtest.h>

#include "bridge_fingerprints.h"
#include "catenae/bridge.h"
#include "catenae/profile.h"
#include "test_rational_reference.h"

namespace {

    namespace fp = catenae_test::bridge_fingerprints;
    namespace rr = catenae_test::rational_reference;
    using catenae::ratio_t;

    /// The generator's bridge input: the first 480 frames of the shared stream.
    constexpr std::size_t input_frames = 480;

    /// The stage from rest over the input in one call, then its tail of zeros in another: the run
    /// and SampleRateTap's flush (taps() zeros).
    template <typename S, typename Ratio, typename Profile, std::size_t Slack = 64>
    std::vector<catenae::storage_t<S>> flushed() {
        using stage              = catenae::basic_bridge<S, rr::channels, Ratio, Profile, Slack>;
        using v                  = catenae::storage_t<S>;
        const std::vector<v>  in = rr::input<v>(input_frames);
        const stage           s{};
        const auto            st = std::make_unique<typename stage::state>();
        catenae::no_workspace ws{};
        s.reset(*st);
        std::vector<v>    out((stage::outputs_from_rest(input_frames) + stage::max_outputs_for(s.tail_frames()))
                              * rr::channels);
        const std::size_t ran =
            s.run(*st, ws, catenae::span<const v>(in.data(), in.size()), catenae::span<v>(out.data(), out.size()));
        const std::vector<v> zeros(s.tail_frames() * rr::channels, v{0});
        const std::size_t    tail =
            s.run(*st, ws, catenae::span<const v>(zeros.data(), zeros.size()),
                  catenae::span<v>(out.data() + ran * rr::channels, out.size() - ran * rr::channels));
        out.resize((ran + tail) * rr::channels);
        return out;
    }

    const fp::row* find(std::uint32_t l, std::uint32_t m, std::size_t profile) {
        for (const fp::row& r : fp::rows) {
            if (r.up == l && r.down == m && r.profile == profile) {
                return &r;
            }
        }
        return nullptr;
    }

    /// One direction at one profile: double, Q15 and Q31 SampleRateTap's bits through the run and
    /// the flush, Q4.27 Q31's words, float within `float_bound` of the block's peak from double, and
    /// two other slacks double's bits.
    template <typename Ratio, typename Profile>
    void check(std::size_t profile, double float_bound) {
        const fp::row* pin = find(Ratio::up, Ratio::down, profile);
        ASSERT_NE(pin, nullptr);
        const std::vector<double> d = flushed<double, Ratio, Profile>();
        ASSERT_EQ(d.size(), pin->frames * rr::channels) << Ratio::up << "/" << Ratio::down;
        EXPECT_EQ(rr::fingerprint(d), pin->f64) << Ratio::up << "/" << Ratio::down << " in double";
        EXPECT_EQ(rr::fingerprint(flushed<catenae::q15, Ratio, Profile>()), pin->q15) << " in Q15";
        EXPECT_EQ(rr::fingerprint(flushed<catenae::q31, Ratio, Profile>()), pin->q31) << " in Q31";
        EXPECT_EQ(rr::fingerprint(flushed<catenae::q4_27, Ratio, Profile>()), pin->q31) << " in Q4.27";
        EXPECT_EQ(rr::fingerprint(flushed<double, Ratio, Profile, 0>()), pin->f64) << " at slack 0";
        EXPECT_EQ(rr::fingerprint(flushed<double, Ratio, Profile, 7>()), pin->f64) << " at slack 7";
        const double e = rr::error_of_peak(flushed<float, Ratio, Profile>(), d.data(), d.size());
        EXPECT_LE(e, float_bound) << Ratio::up << "/" << Ratio::down << " in float";
        std::printf("[ floor ] %" PRIu32 "/%" PRIu32 " at profile %u: float within %.3g of the peak from double\n",
                    Ratio::up, Ratio::down, static_cast<unsigned>(profile), e);
    }

    // float's floors against double, a fraction of the block's peak, measured on x86-64 (GCC 13, the battery's
    // contraction off) and pinned at twice. Verifies CAT-BRIDGE-005.
    TEST(bridge_reference, UpIsSampleRateTaps) {
        check<ratio_t<160, 147>, catenae::super_economy>(0, 2.2e-07);
        check<ratio_t<160, 147>, catenae::economy>(1, 3e-07);
        check<ratio_t<160, 147>, catenae::balanced>(2, 2.7e-07);
        check<ratio_t<160, 147>, catenae::transparent>(3, 2.9e-07);
    }

    /// The design's stored rows in double against SampleRateTap's phase table's, by fingerprint.
    template <typename Ratio, typename Profile>
    void rows_are_sample_rate_taps(std::size_t profile) {
        using design       = typename catenae::basic_bridge<double, 1, Ratio, Profile>::design;
        const fp::row* pin = find(Ratio::up, Ratio::down, profile);
        ASSERT_NE(pin, nullptr);
        const std::vector<double> rows(design::rows.begin(), design::rows.end());
        EXPECT_EQ(rows.size(), design::stored_rows * design::taps_per_phase);
        EXPECT_EQ(rr::fingerprint(rows), pin->rows) << Ratio::up << "/" << Ratio::down << " at profile " << profile;
    }

    // Verifies CAT-BRIDGE-TABLES-001.
    TEST(bridge_reference, TheTablesAreSampleRateTaps) {
        using up   = ratio_t<160, 147>;
        using down = ratio_t<147, 160>;
        rows_are_sample_rate_taps<up, catenae::super_economy>(0);
        rows_are_sample_rate_taps<up, catenae::economy>(1);
        rows_are_sample_rate_taps<up, catenae::balanced>(2);
        rows_are_sample_rate_taps<up, catenae::transparent>(3);
        rows_are_sample_rate_taps<down, catenae::super_economy>(0);
        rows_are_sample_rate_taps<down, catenae::economy>(1);
        rows_are_sample_rate_taps<down, catenae::balanced>(2);
        rows_are_sample_rate_taps<down, catenae::transparent>(3);
    }

    // Verifies CAT-BRIDGE-005.
    TEST(bridge_reference, DownIsSampleRateTaps) {
        check<ratio_t<147, 160>, catenae::super_economy>(0, 3.2e-07);
        check<ratio_t<147, 160>, catenae::economy>(1, 3.2e-07);
        check<ratio_t<147, 160>, catenae::balanced>(2, 3.2e-07);
        check<ratio_t<147, 160>, catenae::transparent>(3, 5.2e-07);
    }

} // namespace
