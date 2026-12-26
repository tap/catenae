/// @file test_analyzer_harness.cpp
/// @brief The generic tests of an analyzer, on the library's meters and on broken ones each must catch.
//
// Copyright 2026 Timothy Place
//
// catenae_test/analyzer_harness.h, which an analyzer of any library runs (docs/contracts/outside.md).
// Every analyzer of the library passes its four checks, and for each check an analyzer broken in the
// one way it exists to find fails it, and passes the others where it can.

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/analyzer_traits.h"
#include "catenae/autocorrelation.h"
#include "catenae/cross_correlation.h"
#include "catenae/loudness_meter.h"
#include "catenae/peak_meter.h"
#include "catenae/ppm_meter.h"
#include "catenae/rms_meter.h"
#include "catenae/true_peak_meter.h"
#include "catenae_fixtures/edges.h"
#include "catenae_test/analyzer_harness.h"

namespace {

    /// What is wrong with a summing meter.
    enum class flaw {
        none,
        reset_reads,     ///< its reset leaves the sum
        starts_at_one,   ///< its count is 1 at rest
        completes_late,  ///< a result every two hops
        completes_early, ///< a result every half hop
        one_a_call,      ///< a call that spans several hops counts one
        call_restarts,   ///< the hop's sum starts again with each call
        reading_counts,  ///< its result writes the state
    };

    /// Each hop's sum, a hop 8 frames of one channel, broken as `Flaw` says.
    template <flaw Flaw>
    class summing {
      public:
        using input_port                           = catenae::port<float, 1>;
        using result_type                          = float;
        static constexpr std::size_t hop_frames    = 8;
        static constexpr std::size_t window_frames = 8;

        struct state {
            float                 sum;
            float                 last;
            std::uint32_t         frames;
            std::uint32_t         ready;
            mutable std::uint32_t reads;
        };

        void reset(state& st) const noexcept {
            if (Flaw != flaw::reset_reads) {
                st.sum = 0.0f;
            }
            st.last   = 0.0f;
            st.frames = 0;
            st.ready  = Flaw == flaw::starts_at_one ? 1 : 0;
            st.reads  = 0;
        }

        void analyze(state& st, catenae::span<const float> in) const noexcept {
            const std::uint32_t before = st.ready;
            if (Flaw == flaw::call_restarts) {
                st.sum = 0.0f;
            }
            for (const float x : in) {
                st.sum += x;
                if (++st.frames == k_length) {
                    st.last   = st.sum;
                    st.sum    = 0.0f;
                    st.frames = 0;
                    ++st.ready;
                }
            }
            if (Flaw == flaw::one_a_call && st.ready != before) {
                st.ready = before + 1;
            }
        }

        float result(const state& st) const noexcept {
            if (Flaw == flaw::reading_counts) {
                ++st.reads;
            }
            return st.last;
        }

        std::uint32_t results_ready(const state& st) const noexcept {
            return st.ready;
        }

      private:
        static constexpr std::uint32_t k_length = Flaw == flaw::completes_late    ? 16
                                                  : Flaw == flaw::completes_early ? 4
                                                                                  : 8;
    };

    /// Each hop's largest sample, in a format's own values, its reset leaving the running peak where
    /// it is `Forgetful`.
    template <typename S, std::size_t Hop, bool Forgetful>
    class running_peak {
      public:
        using input_port                           = catenae::port<S, 1>;
        using result_type                          = typename input_port::value_type;
        static constexpr std::size_t hop_frames    = Hop;
        static constexpr std::size_t window_frames = Hop;

        struct state {
            result_type   running;
            result_type   last;
            std::uint32_t frames;
            std::uint32_t ready;
        };

        void reset(state& st) const noexcept {
            if (!Forgetful) {
                st.running = 0;
            }
            st.last   = 0;
            st.frames = 0;
            st.ready  = 0;
        }

        void analyze(state& st, typename input_port::input_view in) const noexcept {
            for (const result_type x : in) {
                st.running = std::max(st.running, x);
                if (++st.frames == Hop) {
                    st.last    = st.running;
                    st.running = 0;
                    st.frames  = 0;
                    ++st.ready;
                }
            }
        }

        result_type result(const state& st) const noexcept {
            return st.last;
        }

        std::uint32_t results_ready(const state& st) const noexcept {
            return st.ready;
        }
    };

    /// The sum of a window of 16 hops, right until the window has filled and then restarting its hop
    /// with each call.
    class wrong_once_full {
      public:
        using input_port                           = catenae::port<float, 1>;
        using result_type                          = float;
        static constexpr std::size_t hop_frames    = 8;
        static constexpr std::size_t window_frames = 128;
        static constexpr bool        rests_at_zero = true;

        struct state {
            std::array<float, 16> sums;
            float                 sum;
            float                 latest;
            std::uint32_t         frames;
            std::uint32_t         ready;
        };

        void analyze(state& st, catenae::span<const float> in) const noexcept {
            if (st.ready >= st.sums.size()) {
                st.sum = 0.0f;
            }
            for (const float x : in) {
                st.sum += x;
                if (++st.frames == hop_frames) {
                    st.sums[st.ready % st.sums.size()] = st.sum;
                    st.latest                          = 0.0f;
                    for (const float hop : st.sums) {
                        st.latest += hop;
                    }
                    st.sum    = 0.0f;
                    st.frames = 0;
                    ++st.ready;
                }
            }
        }

        float result(const state& st) const noexcept {
            return st.latest;
        }

        std::uint32_t results_ready(const state& st) const noexcept {
            return st.ready;
        }
    };

    /// A hop in a span, in a struct: a view its type does not show.
    struct described_hop {
        catenae::span<const float> values;
        float                      first;
    };

    /// A result that is a view of the state: each frame of the hop, in a span, or in a struct that
    /// holds one.
    template <typename Result>
    class last_hop {
      public:
        using input_port                           = catenae::port<float, 1>;
        using result_type                          = Result;
        static constexpr std::size_t hop_frames    = 8;
        static constexpr std::size_t window_frames = 8;
        static constexpr bool        rests_at_zero = true;

        struct state {
            std::array<float, 8> hop;
            std::array<float, 8> latest;
            std::uint32_t        frames;
            std::uint32_t        ready;
        };

        void analyze(state& st, catenae::span<const float> in) const noexcept {
            for (const float x : in) {
                st.hop[st.frames] = x;
                if (++st.frames == hop_frames) {
                    st.latest = st.hop;
                    st.frames = 0;
                    ++st.ready;
                }
            }
        }

        result_type result(const state& st) const noexcept {
            if constexpr (std::is_same<Result, described_hop>::value) {
                return described_hop{st.latest, st.latest[0]};
            }
            else {
                return st.latest;
            }
        }

        std::uint32_t results_ready(const state& st) const noexcept {
            return st.ready;
        }
    };

} // namespace


namespace catenae {

    template <flaw Flaw>
    struct is_analyzer<summing<Flaw>> : std::true_type {};

    template <typename S, std::size_t Hop, bool Forgetful>
    struct is_analyzer<running_peak<S, Hop, Forgetful>> : std::true_type {};

    template <>
    struct is_analyzer<wrong_once_full> : std::true_type {};

    template <typename Result>
    struct is_analyzer<last_hop<Result>> : std::true_type {};

} // namespace catenae


namespace {

    template <typename Analyzer>
    void expect_all_pass(const Analyzer& analyzer, std::size_t hops = catenae_test::default_hops<Analyzer>()) {
        EXPECT_TRUE(catenae_test::results_ignore_storage(analyzer, hops));
        EXPECT_TRUE(catenae_test::results_complete_each_hop(analyzer, hops));
        EXPECT_TRUE(catenae_test::reading_changes_nothing(analyzer, hops));
        EXPECT_TRUE(catenae_test::splitting_gives_the_same_results(analyzer, hops));
    }

    // Each rests at zero, so its storage is what its tap's reset leaves over the garbage.
    // @relation(CAT-ANALYZER-003, CAT-ANALYZER-006, CAT-ANALYZER-007, CAT-TAP-007, scope=function)
    TEST(analyzer_harness, TheLibrarysAnalyzersPass) {
        expect_all_pass(catenae::peak_meter<catenae::q15, 2, 16, 64>{});
        expect_all_pass(catenae::rms_meter<float, 2, 16, 64>{});
        expect_all_pass(catenae::true_peak_meter<float, 2, 16, 32>{});
        expect_all_pass(catenae::autocorrelation<float, 2, 40, 16, 32>{});
        expect_all_pass(catenae::cross_correlation<float, 3, 2, 0, 20, 16, 32>{});
        const auto programme = catenae::ppm_meter<float, 2, 16>::from_spec(catenae::ppm_spec{});
        ASSERT_TRUE(programme.has_value());
        expect_all_pass(*programme);
        // At 8 kHz, 5 hops to a step of 100 ms: its window, the short-term's 3 s, is 150 hops.
        const auto loudness =
            catenae::loudness_meter<float, 2, 160, 5>::from_spec(catenae::loudness_spec{}.with_sample_rate_hz(8000.0));
        ASSERT_TRUE(loudness.has_value());
        expect_all_pass(*loudness);
    }

    // The fixtures too, a hop of a frame, and a result that is a view, read as the values it views.
    // @relation(CAT-ANALYZER-003, CAT-ANALYZER-005, CAT-ANALYZER-006, CAT-ANALYZER-007, scope=function)
    TEST(analyzer_harness, FixturesPass) {
        expect_all_pass(summing<flaw::none>{});
        expect_all_pass(catenae_fixtures::peak_meter<3, 8>{});
        expect_all_pass(catenae_fixtures::peak_meter<1, 1>{});
        expect_all_pass(last_hop<catenae::span<const float>>{});
        expect_all_pass(running_peak<catenae::q15, 32, false>{});
        expect_all_pass(running_peak<catenae::q31, 32, false>{});
    }

    // A struct with a view in it differs by its bytes though the analyzer is right: the check says
    // what to give it, and passes with that.
    // @relation(CAT-ANALYZER-006, CAT-ANALYZER-007, scope=function)
    TEST(analyzer_harness, AViewInAStructIsReadByTheCallersFunction) {
        const last_hop<described_hop> right{};
        const auto                    says = [](const described_hop& hop) {
            std::vector<float> values(hop.values.begin(), hop.values.end());
            values.push_back(hop.first);
            return values;
        };
        EXPECT_TRUE(catenae_test::results_ignore_storage(right, 13, says));
        EXPECT_TRUE(catenae_test::reading_changes_nothing(right, 13, says));
        EXPECT_TRUE(catenae_test::splitting_gives_the_same_results(right, 13, says));
        const auto storage = catenae_test::results_ignore_storage(right);
        ASSERT_FALSE(storage);
        EXPECT_NE(std::string(storage.message()).find("needs a function `read`"), std::string::npos);
        const auto split = catenae_test::splitting_gives_the_same_results(right);
        ASSERT_FALSE(split);
        EXPECT_NE(std::string(split.message()).find("needs a function `read`"), std::string::npos);
        // What is seen to be a view, which does not compile without one.
        using view = catenae::span<const float>;
        static_assert(catenae_test::is_view<view>::value && catenae_test::is_view<const float*>::value, "each alone");
        static_assert(catenae_test::is_view<std::array<view, 2>>::value, "an array of them");
        static_assert(catenae_test::is_view<catenae::table_view<float, 2>>::value, "what says it holds one");
        static_assert(!catenae_test::is_view<std::array<float, 2>>::value, "values");
    }

    // @relation(CAT-ANALYZER-007, scope=function)
    TEST(analyzer_harness, StorageCheckCatchesAForgottenMember) {
        using broken = summing<flaw::reset_reads>;
        EXPECT_FALSE(catenae_test::results_ignore_storage(broken{}));
        EXPECT_TRUE(catenae_test::results_complete_each_hop(broken{}));
        EXPECT_TRUE(catenae_test::reading_changes_nothing(broken{}));
        EXPECT_TRUE(catenae_test::splitting_gives_the_same_results(broken{}));
        // A running peak: noise near full scale covers most of what the storage held, silence none.
        EXPECT_FALSE((catenae_test::results_ignore_storage(running_peak<float, 32, true>{})));
        EXPECT_FALSE((catenae_test::results_ignore_storage(running_peak<catenae::q15, 32, true>{})));
        EXPECT_FALSE((catenae_test::results_ignore_storage(running_peak<catenae::q15, 480, true>{})));
        EXPECT_FALSE((catenae_test::results_ignore_storage(running_peak<catenae::q31, 32, true>{})));
    }

    // @relation(CAT-ANALYZER-003, scope=function)
    TEST(analyzer_harness, CountCheckCatchesEachWrongCount) {
        EXPECT_FALSE(catenae_test::results_complete_each_hop(summing<flaw::starts_at_one>{}));
        EXPECT_FALSE(catenae_test::results_complete_each_hop(summing<flaw::completes_late>{}));
        EXPECT_FALSE(catenae_test::results_complete_each_hop(summing<flaw::completes_early>{}));
        EXPECT_FALSE(catenae_test::results_complete_each_hop(summing<flaw::one_a_call>{}));
        EXPECT_TRUE(catenae_test::splitting_gives_the_same_results(summing<flaw::completes_late>{}));
        EXPECT_TRUE(catenae_test::results_ignore_storage(summing<flaw::one_a_call>{}));
        EXPECT_TRUE(catenae_test::reading_changes_nothing(summing<flaw::one_a_call>{}));
    }

    // @relation(CAT-ANALYZER-003, scope=function)
    TEST(analyzer_harness, ReadingCheckCatchesAStateThatChanges) {
        using broken = summing<flaw::reading_counts>;
        EXPECT_FALSE(catenae_test::reading_changes_nothing(broken{}));
        EXPECT_TRUE(catenae_test::results_ignore_storage(broken{}));
        EXPECT_TRUE(catenae_test::results_complete_each_hop(broken{}));
        EXPECT_TRUE(catenae_test::splitting_gives_the_same_results(broken{}));
    }

    // @relation(CAT-ANALYZER-006, scope=function)
    TEST(analyzer_harness, SplittingCheckCatchesCallDependentResults) {
        using broken = summing<flaw::call_restarts>;
        EXPECT_FALSE(catenae_test::splitting_gives_the_same_results(broken{}));
        EXPECT_TRUE(catenae_test::results_ignore_storage(broken{}));
        EXPECT_TRUE(catenae_test::results_complete_each_hop(broken{}));
        EXPECT_TRUE(catenae_test::reading_changes_nothing(broken{}));
        // And a call of several hops that counts one, and a call of a hop that completes two.
        EXPECT_FALSE(catenae_test::splitting_gives_the_same_results(summing<flaw::one_a_call>{}));
        EXPECT_FALSE(catenae_test::splitting_gives_the_same_results(summing<flaw::completes_early>{}));
    }

    // The hops a check runs unless it is told: those of the window and 12 more, so that an analyzer
    // wrong only once its window is full is seen, as it is not in fewer.
    // @relation(CAT-ANALYZER-006, scope=function)
    TEST(analyzer_harness, ByDefaultTheWindowFills) {
        static_assert(catenae_test::default_hops<wrong_once_full>() == 28, "16 hops of window and 12");
        static_assert(catenae_test::default_hops<catenae::rms_meter<float, 1, 16, 64>>() == 16, "4 and 12");
        EXPECT_FALSE(catenae_test::splitting_gives_the_same_results(wrong_once_full{}));
        EXPECT_TRUE(catenae_test::splitting_gives_the_same_results(wrong_once_full{}, 12));
    }

} // namespace
