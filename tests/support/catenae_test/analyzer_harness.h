/// @file analyzer_harness.h
/// @brief The generic tests every analyzer runs, and every result an analyzer completes over a signal.
//
// Copyright 2026 Timothy Place
//
// Each check takes an analyzer's configuration and returns a GoogleTest AssertionResult that names
// what broke. They drive the analyzer through its own analyze, with its own state, as a tap will,
// from the rest its tap brings it to; the input is the harness's deterministic pseudo-random signal,
// over an interleaved port of any sample format or a spectrum.
//
//   results_ignore_storage            storage filled with garbage then reset, and zeroed then reset,
//                                     give the same counts and bit-equal results, over the signal
//                                     and over silence
//   results_complete_each_hop         results_ready after n frames from reset is n / hop_frames, in
//                                     calls of a frame, of several hops and in one call
//   reading_changes_nothing           result and results_ready leave the state's bytes as they were
//   splitting_gives_the_same_results  after any call of any split, the latest result is, bit for
//                                     bit, the result of the same count from calls of a hop
//
// Each runs `hops` hops and half of one more: unless it is given a count, the hops that fill the
// analyzer's window and 12 more. An analyzer whose results reach further back than its window says
// is given more, and one given fewer hops than its window holds is never seen with it full.
//
// Results are compared by their bytes. A result that is a span is read as the values it views; one
// that holds a view, or whose type has padding, is given a function `read` that returns what it
// says as a std::vector of values with no padding. A view, a pointer or an array of them without
// one does not compile. A view inside a struct of the author's cannot be seen unless the author
// specialises holds_view for it: without that, a check fails on a right analyzer, and says to give
// `read`.
//
// The tap that puts the analyzer in a chain is a stage: harness.h's checks take it.

#ifndef CATENAE_TESTS_SUPPORT_CATENAE_TEST_ANALYZER_HARNESS_H
#define CATENAE_TESTS_SUPPORT_CATENAE_TEST_ANALYZER_HARNESS_H

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "audio_path.h"
#include "catenae/analyzer_traits.h"
#include "catenae/span.h"
#include "catenae/table_view.h"
#include "catenae/tap.h"
#include "harness.h"

namespace catenae_test {

    /// Whether a result is a span, whose bytes are an address and not what it says.
    template <typename R>
    struct is_span : std::false_type {};

    template <typename T, std::size_t N>
    struct is_span<catenae::span<T, N>> : std::true_type {};

    /// Whether a result is seen to view what it does not own: a span, a pointer, what its author says
    /// holds a view, or an array of one of these. A view inside any other struct is not seen.
    template <typename R>
    struct is_view
    : std::bool_constant<is_span<R>::value || std::is_pointer<R>::value || catenae::holds_view<R>::value> {};

    template <typename R, std::size_t N>
    struct is_view<std::array<R, N>> : is_view<R> {};

    /// Whether two results are the same bits.
    template <typename R>
    bool same_bits(const R& a, const R& b) {
        return std::memcmp(&a, &b, sizeof(R)) == 0;
    }

    /// Whether two runs' results are the same bits, one by one.
    template <typename R>
    ::testing::AssertionResult same_results(const std::vector<R>& a, const std::vector<R>& b) {
        if (a.size() != b.size()) {
            return ::testing::AssertionFailure() << a.size() << " results against " << b.size();
        }
        for (std::size_t i = 0; i < a.size(); ++i) {
            if (!catenae_test::same_bits(a[i], b[i])) {
                return ::testing::AssertionFailure() << "result " << i << " differs";
            }
        }
        return ::testing::AssertionSuccess();
    }

    /// What a result says, as values to compare: a span's, or any other's bytes.
    struct result_values {
        template <typename R>
        auto operator()(const R& result) const {
            if constexpr (is_span<R>::value) {
                return std::vector<typename R::value_type>(result.begin(), result.end());
            }
            else {
                static_assert(std::is_trivially_copyable<R>::value && !is_view<R>::value,
                              "a result that holds a view is given a function that reads what it says");
                return bytes_of(result);
            }
        }

      private:
        template <typename R>
        static std::vector<unsigned char> bytes_of(const R& result) {
            std::vector<unsigned char> bytes(sizeof(R));
            std::memcpy(bytes.data(), &result, sizeof(R));
            return bytes;
        }
    };

    /// Whether a result is arithmetic values alone, whose bytes are all it says.
    template <typename R>
    struct is_values : std::is_arithmetic<R> {};

    template <typename R, std::size_t N>
    struct is_values<std::array<R, N>> : is_values<R> {};

    /// What a check adds where two readings differ and their counts do not: a struct compared by its
    /// bytes may hold a view or padding, which a right analyzer's differ by.
    template <typename Analyzer, typename Read>
    const char* reading_hint() {
        using result_type = typename Analyzer::result_type;
        return std::is_same<Read, result_values>::value && !is_values<result_type>::value
                       && !is_span<result_type>::value
                   ? "; results are compared by their bytes, so one that holds a view, or whose type has padding, "
                     "needs a function `read`, the check's last argument"
                   : "";
    }

    /// The hops a check runs unless it is given a count: those that fill the analyzer's window, and
    /// 12 more, so that what goes wrong only once the window is full is reached.
    template <typename Analyzer>
    constexpr std::size_t default_hops() noexcept {
        return ((Analyzer::window_frames + Analyzer::hop_frames - 1) / Analyzer::hop_frames) + 12;
    }

    /// One analyzer and its state, brought to rest by its tap over bytes of `fill`: what each check
    /// drives. The state is on the heap, since a detector's or a correlation's is larger than a
    /// target's stack.
    template <typename Analyzer>
    class analyzer_driver {
      public:
        using traits                           = catenae::analyzer_traits<Analyzer>;
        using state                            = typename traits::state;
        using input_port                       = typename traits::input_port;
        using value_type                       = typename input_port::value_type;
        static constexpr std::size_t per_frame = input_port::values_per_frame;
        static_assert(std::is_same<typename input_port::input_view, catenae::span<const value_type>>::value,
                      "the checks drive an analyzer of one span: interleaved audio or a spectrum, as a tap does");

        analyzer_driver(const Analyzer& analyzer, unsigned char fill)
        : m_analyzer(analyzer)
        , m_state(std::make_unique<state>()) {
            std::memset(m_state.get(), fill, sizeof(state));
            catenae::tap<input_port::channels, Analyzer>(m_analyzer).reset(*m_state);
        }

        const Analyzer& analyzer() const noexcept {
            return m_analyzer;
        }

        const state& current() const noexcept {
            return *m_state;
        }

        /// Analyzes n frames of the input from frame `from`.
        void analyze(const std::vector<value_type>& in, std::size_t from, std::size_t n) noexcept {
            const catenae::span<const value_type> view(in.data() + (from * per_frame), n * per_frame);
            catenae_test::on_audio_path([&]() noexcept { m_analyzer.analyze(*m_state, view); });
        }

        std::uint32_t ready() const noexcept {
            return m_analyzer.results_ready(*m_state);
        }

        /// The latest result, as `read` gives it.
        template <typename Read>
        auto reading(const Read& read) const {
            return read(m_analyzer.result(*m_state));
        }

      private:
        Analyzer               m_analyzer;
        std::unique_ptr<state> m_state;
    };

    /// Input of `frames` frames for an analyzer: noise in its port's own values.
    template <typename Analyzer>
    std::vector<typename Analyzer::input_port::value_type> analyzer_input(std::size_t frames, std::uint32_t seed) {
        signal                                                 s(seed);
        std::vector<typename Analyzer::input_port::value_type> in(frames * Analyzer::input_port::values_per_frame);
        for (auto& v : in) {
            v = s.next<typename Analyzer::input_port::value_type>();
        }
        return in;
    }

    /// Every result `analyzer` completes over `in` from reset, in calls of 0 to `largest` frames
    /// (`largest` at most a hop, so no call completes two); in one call when `largest` is 0, the
    /// last result alone. For a result that owns what it says: a view is of the state, which goes, and
    /// one inside a struct is not seen here either.
    template <typename Analyzer>
    std::vector<typename Analyzer::result_type>
    results_of(const Analyzer& analyzer, const std::vector<typename Analyzer::input_port::value_type>& in,
               std::size_t largest, std::uint32_t seed) {
        using result_type = typename Analyzer::result_type;
        static_assert(!is_view<result_type>::value, "a result that is a view does not outlive the state it reads");
        analyzer_driver<Analyzer>      d(analyzer, 0x5A); // reset must not read it
        std::vector<result_type>       out;
        const std::size_t              frames = in.size() / analyzer_driver<Analyzer>::per_frame;
        const std::vector<std::size_t> sizes =
            largest == 0 ? std::vector<std::size_t>{frames} : splits(frames, largest, seed);
        std::size_t   at   = 0;
        std::uint32_t seen = 0;
        for (const std::size_t n : sizes) {
            d.analyze(in, at, n);
            at += n;
            const std::uint32_t ready = d.ready();
            if (ready != seen) {
                EXPECT_TRUE(largest == 0 || ready - seen == 1u) << "a call of at most a hop completed two results";
                out.push_back(d.analyzer().result(d.current()));
                seen = ready;
            }
        }
        return out;
    }

    /// The frames of a check's input: whole hops and half of one more.
    template <typename Analyzer>
    constexpr std::size_t frames_of(std::size_t hops) noexcept {
        return (hops * Analyzer::hop_frames) + (Analyzer::hop_frames / 2);
    }

    /// One pass of results_ignore_storage: a state reset over bytes of `fill` against one reset over
    /// zero, through `in` in calls of `sizes`.
    template <typename Analyzer, typename Read>
    ::testing::AssertionResult
    storage_is_ignored(const Analyzer& analyzer, const std::vector<typename Analyzer::input_port::value_type>& in,
                       const std::vector<std::size_t>& sizes, unsigned fill, const Read& read) {
        analyzer_driver<Analyzer> zero(analyzer, 0x00);
        analyzer_driver<Analyzer> garbage(analyzer, static_cast<unsigned char>(fill));
        std::size_t               at = 0;
        for (std::size_t call = 0; call <= sizes.size(); ++call) {
            const bool counts_agree = zero.ready() == garbage.ready();
            if (!counts_agree || !catenae_test::bit_equal(zero.reading(read), garbage.reading(read))) {
                return ::testing::AssertionFailure()
                       << "a state reset over bytes of " << fill << " and one reset over zero differ after " << at
                       << " frames" << (counts_agree ? reading_hint<Analyzer, Read>() : "");
            }
            if (call < sizes.size()) {
                zero.analyze(in, at, sizes[call]);
                garbage.analyze(in, at, sizes[call]);
                at += sizes[call];
            }
        }
        return ::testing::AssertionSuccess();
    }

    /// Storage filled with garbage then reset, and zeroed then reset, give the same count and the
    /// same reading at rest and after every call, over noise and over silence. Three patterns are the
    /// stage's check's, and 0x7F bytes a fixed-point format's largest samples, a running peak's worst;
    /// silence shows a peak that noise near full scale hides. An analyzer that rests at zero has no
    /// reset to be wrong: there it is the tap's zeroing the check holds.
    template <typename Analyzer, typename Read = result_values>
    ::testing::AssertionResult results_ignore_storage(const Analyzer& analyzer,
                                                      std::size_t     hops = default_hops<Analyzer>(),
                                                      const Read&     read = Read{}) {
        const std::size_t frames  = frames_of<Analyzer>(hops);
        const auto        noise   = analyzer_input<Analyzer>(frames, 61);
        const auto        silence = decltype(noise)(noise.size());
        const auto        sizes   = splits(frames, Analyzer::hop_frames, 62);
        for (const unsigned fill : {0xA5u, 0x5Au, 0x7Fu, 0xFFu}) {
            const auto over_noise = catenae_test::storage_is_ignored(analyzer, noise, sizes, fill, read);
            if (!over_noise) {
                return ::testing::AssertionFailure() << "over noise, " << over_noise.message();
            }
            const auto over_silence = catenae_test::storage_is_ignored(analyzer, silence, sizes, fill, read);
            if (!over_silence) {
                return ::testing::AssertionFailure() << "over silence, " << over_silence.message();
            }
        }
        return ::testing::AssertionSuccess();
    }

    /// results_ready is 0 at rest and n / hop_frames after n frames, whatever calls brought them:
    /// of a frame, of up to three hops and a frame, and one of every frame.
    template <typename Analyzer>
    ::testing::AssertionResult results_complete_each_hop(const Analyzer& analyzer,
                                                         std::size_t     hops = default_hops<Analyzer>()) {
        constexpr std::size_t hop    = Analyzer::hop_frames;
        const std::size_t     frames = frames_of<Analyzer>(hops);
        const auto            in     = analyzer_input<Analyzer>(frames, 63);
        for (const std::size_t largest : {std::size_t{1}, (3 * hop) + 1, std::size_t{0}}) {
            analyzer_driver<Analyzer>      d(analyzer, 0x5A);
            const std::vector<std::size_t> sizes =
                largest == 0 ? std::vector<std::size_t>{0, frames} : splits(frames, largest, 64);
            std::size_t at = 0;
            if (d.ready() != 0) {
                return ::testing::AssertionFailure() << "results_ready is " << d.ready() << " at rest";
            }
            for (const std::size_t n : sizes) {
                d.analyze(in, at, n);
                at += n;
                if (d.ready() != at / hop) {
                    return ::testing::AssertionFailure()
                           << at << " frames from reset, the last " << n << " of them in one call, completed "
                           << d.ready() << " results, and hop_frames is " << hop;
                }
            }
        }
        return ::testing::AssertionSuccess();
    }

    /// Reading the count and the result, at rest and after every call, leaves the state's bytes as
    /// they were.
    template <typename Analyzer, typename Read = result_values>
    ::testing::AssertionResult reading_changes_nothing(const Analyzer& analyzer,
                                                       std::size_t     hops = default_hops<Analyzer>(),
                                                       const Read&     read = Read{}) {
        using state                       = typename analyzer_driver<Analyzer>::state;
        const std::size_t          frames = frames_of<Analyzer>(hops);
        const auto                 in     = analyzer_input<Analyzer>(frames, 65);
        analyzer_driver<Analyzer>  d(analyzer, 0x5A);
        const auto                 sizes = splits(frames, Analyzer::hop_frames, 66);
        std::vector<unsigned char> before(sizeof(state));
        std::size_t                at = 0;
        for (std::size_t call = 0; call <= sizes.size(); ++call) {
            std::memcpy(before.data(), &d.current(), sizeof(state));
            static_cast<void>(d.ready());
            static_cast<void>(d.reading(read));
            if (std::memcmp(before.data(), &d.current(), sizeof(state)) != 0) {
                return ::testing::AssertionFailure() << "reading a result changed the state, " << at << " frames in";
            }
            if (call < sizes.size()) {
                d.analyze(in, at, sizes[call]);
                at += sizes[call];
            }
        }
        return ::testing::AssertionSuccess();
    }

    /// Any split of one input into calls gives the same results: after each call, the latest is, bit
    /// for bit, the one of that count from calls of a hop, a call that completes several hops
    /// included; and every split completes as many.
    template <typename Analyzer, typename Read = result_values>
    ::testing::AssertionResult splitting_gives_the_same_results(const Analyzer& analyzer,
                                                                std::size_t     hops = default_hops<Analyzer>(),
                                                                const Read&     read = Read{}) {
        constexpr std::size_t     hop    = Analyzer::hop_frames;
        const std::size_t         frames = frames_of<Analyzer>(hops);
        const auto                in     = analyzer_input<Analyzer>(frames, 67);
        analyzer_driver<Analyzer> by_hop(analyzer, 0x5A);
        // The reading at rest, then each result as it completes.
        std::vector<decltype(by_hop.reading(read))> results{by_hop.reading(read)};
        for (std::size_t at = 0; at < frames; at += hop) {
            by_hop.analyze(in, at, std::min(hop, frames - at));
            if (by_hop.ready() == results.size()) {
                results.push_back(by_hop.reading(read));
            }
            else if (by_hop.ready() != results.size() - 1) {
                return ::testing::AssertionFailure() << "a call of a hop completed more than one result";
            }
        }
        const std::array<std::size_t, 6> largest{1, 7, hop, hop + 1, (3 * hop) + 1, frames};
        for (std::uint32_t pattern = 0; pattern < largest.size(); ++pattern) {
            analyzer_driver<Analyzer> d(analyzer, 0x5A);
            // The last pattern is one call, the longest there is.
            const std::vector<std::size_t> sizes = largest[pattern] == frames
                                                       ? std::vector<std::size_t>{frames}
                                                       : splits(frames, largest[pattern], 70 + pattern);
            std::size_t                    at    = 0;
            for (const std::size_t n : sizes) {
                d.analyze(in, at, n);
                at += n;
                const bool in_count = d.ready() < results.size();
                if (!in_count || !catenae_test::bit_equal(d.reading(read), results[d.ready()])) {
                    return ::testing::AssertionFailure()
                           << "in calls of up to " << largest[pattern] << " frames, the result read after " << at
                           << " frames is not the one calls of a hop give"
                           << (in_count ? reading_hint<Analyzer, Read>() : "");
                }
            }
            if (d.ready() != results.size() - 1) {
                return ::testing::AssertionFailure() << "calls of up to " << largest[pattern] << " frames completed "
                                                     << d.ready() << " results, calls of a hop " << results.size() - 1;
            }
        }
        return ::testing::AssertionSuccess();
    }

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_CATENAE_TEST_ANALYZER_HARNESS_H
