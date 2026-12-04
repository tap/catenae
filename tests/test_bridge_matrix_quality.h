/// @file test_bridge_matrix_quality.h
/// @brief The coverage matrix's 90 rows through bridge, each measured on catenae's own chain: a
/// tone battery at a profile (CAT-BRIDGE-CHAIN-004) and the impulse against the latency, which
/// a file a profile runs (tests/test_bridge_matrix_quality_*.cpp).
//
// Copyright 2026 Timothy Place
//
// Carried from SampleRateTap's rational/tests/test_matrix.cpp at 4496888 (NOTICE.md), whose
// Matrix.EveryRowMeets* and EveryRowStreamsExactlyAndPeaksAtItsLatency ran all 182 rows: the 92
// within a family are tests/test_rational_matrix_quality.h's, and these are the rest. The rows
// are the carried table's (tests/support/bridge_matrix_rows.h), the chains catenae's own
// `bridge_chain`, built from each row's ratios as tests/test_bridge_matrix.cpp builds them, and
// the measurement the one that header states, over the rates along the chain, bridge's two ends
// among them: a passband tone's images and aliases wherever they land, a stopband tone's in the
// passband, and the passband's gain, held to SampleRateTap's bounds (bridge a stage like any
// other: 0.01 dB of ripple at the 70 dB profiles, 0.0001 dB at transparent).

#ifndef CATENAE_TESTS_TEST_BRIDGE_MATRIX_QUALITY_H
#define CATENAE_TESTS_TEST_BRIDGE_MATRIX_QUALITY_H

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <type_traits>
#include <utility>

#include <gtest/gtest.h>

#include "bridge_matrix_rows.h"
#include "catenae/bridge_chain.h"
#include "catenae/profile.h"
#include "test_rational_matrix_quality.h"

// Under an emulator the battery is left to the hosted legs, as the rows within a family are.
#if !defined(CATENAE_TEST_EMULATED)

namespace catenae_test {

    namespace bridge_matrix_quality {

        namespace m  = catenae_test::bridge_matrix;
        namespace q  = catenae_test::rational_quality;
        namespace rq = catenae_test::rational_matrix_quality;

        constexpr std::size_t row_count = sizeof m::rows / sizeof m::rows[0];

        template <std::size_t Row, bool Tier120>
        constexpr m::stage stage_at(std::size_t k) {
            return Tier120 ? m::rows[Row].tier120[k] : m::rows[Row].tier70[k];
        }

        template <std::size_t Row, bool Tier120>
        constexpr std::size_t stages_of() {
            return Tier120 ? m::rows[Row].tier120_stages : m::rows[Row].tier70_stages;
        }

        /// Stage K of a row's chain at a tier as catenae's ratio (variable templates, so a pack
        /// of K expands in a template argument list on every compiler).
        template <std::size_t Row, bool Tier120, std::size_t K>
        constexpr std::uint32_t stage_up = stage_at<Row, Tier120>(K).up;
        template <std::size_t Row, bool Tier120, std::size_t K>
        constexpr std::uint32_t stage_down = stage_at<Row, Tier120>(K).down;
        template <std::size_t Row, bool Tier120, std::size_t K>
        using stage_ratio = catenae::ratio_t<stage_up<Row, Tier120, K>, stage_down<Row, Tier120, K>>;

        template <typename S, std::size_t Row, bool Tier120, typename Profile, typename Index>
        struct row_chain;

        template <typename S, std::size_t Row, bool Tier120, typename Profile, std::size_t... K>
        struct row_chain<S, Row, Tier120, Profile, std::index_sequence<K...>> {
            using type = catenae::bridge_chain<S, 1, Profile, stage_ratio<Row, Tier120, K>...>;
        };

        /// A row's chain at a profile, mono: the 120 dB tier's at transparent, the 70 dB tier's
        /// at the other three, as the matrix runs them.
        template <typename S, std::size_t Row, typename Profile>
        using row_chain_at = typename row_chain<
            S, Row, std::is_same<Profile, catenae::transparent>::value, Profile,
            std::make_index_sequence<stages_of<Row, std::is_same<Profile, catenae::transparent>::value>()>>::type;

        template <typename S, std::size_t Row, typename Profile>
        std::unique_ptr<rq::any_chain<catenae::storage_t<S>>> build() {
            return std::make_unique<rq::chain_of<row_chain_at<S, Row, Profile>>>();
        }

        template <typename S, typename Profile, std::size_t... Row>
        std::array<rq::factory<catenae::storage_t<S>>, sizeof...(Row)> factories_of(std::index_sequence<Row...>) {
            return {{&build<S, Row, Profile>...}};
        }

        /// Every row's factory at a profile, in the rows' order.
        template <typename S, typename Profile>
        std::array<rq::factory<catenae::storage_t<S>>, row_count> factories() {
            return factories_of<S, Profile>(std::make_index_sequence<row_count>{});
        }

        /// Every row at a profile, in a format: every image and alias of a passband tone, and
        /// each of a stopband tone that lands in the passband, at or below the profile's -A; the
        /// passband within the sum of the stages' ripples.
        template <typename S, typename Profile>
        void every_row_meets() {
            using v                  = catenae::storage_t<S>;
            const auto          make = factories<S, Profile>();
            const bool          t120 = std::is_same<Profile, catenae::transparent>::value;
            const double        a_db = static_cast<double>(Profile::attenuation_db);
            rq::row_measurement worst;
            const char* const   name = q::profile_names[q::profile_index<Profile>()];
            for (std::size_t i = 0; i < row_count; ++i) {
                const m::row&                           r      = m::rows[i];
                const std::unique_ptr<rq::any_chain<v>> c      = make[i]();
                const rq::row_measurement               got    = rq::measure_row<v, Profile>(r, *c);
                const std::size_t                       stages = t120 ? r.tier120_stages : r.tier70_stages;
                const double                            delta  = static_cast<double>(stages) * (t120 ? 0.0001 : 0.01);
                EXPECT_LE(got.worst_spur_db, -a_db)
                    << r.src_hz << " -> " << r.dst_hz << " at " << name << ": worst spur";
                EXPECT_LE(got.worst_ripple_db, delta) << r.src_hz << " -> " << r.dst_hz << " at " << name << ": ripple";
                EXPECT_LE(got.worst_image_db, -a_db)
                    << r.src_hz << " -> " << r.dst_hz << " at " << name << ": worst image of a passband tone";
                worst.worst_spur_db   = std::max(worst.worst_spur_db, got.worst_spur_db);
                worst.worst_image_db  = std::max(worst.worst_image_db, got.worst_image_db);
                worst.worst_ripple_db = std::max(worst.worst_ripple_db, got.worst_ripple_db);
                worst.tones += got.tones;
            }
            std::printf(
                "[ measured ] %u rows through bridge at %s in %s, %u tones: worst spur in the passband %.2f dB, "
                "worst image of a passband tone %.2f dB, worst ripple %.6f dB\n",
                q::printable(row_count), name, sizeof(v) == sizeof(float) ? "float" : "double",
                q::printable(worst.tones), worst.worst_spur_db, worst.worst_image_db, worst.worst_ripple_db);
        }

        /// Every row's chain at the tier a profile selects: it counts exactly, peaks within half
        /// a frame of the row's latency, and is silent once flushed.
        template <typename Profile>
        void every_row_streams() {
            const auto make = factories<double, Profile>();
            for (std::size_t i = 0; i < row_count; ++i) {
                rq::row_streams<Profile>(m::rows[i], *make[i]());
            }
        }

    } // namespace bridge_matrix_quality

} // namespace catenae_test

#endif // !defined(CATENAE_TEST_EMULATED)

#endif // CATENAE_TESTS_TEST_BRIDGE_MATRIX_QUALITY_H
