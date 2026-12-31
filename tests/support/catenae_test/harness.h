/// @file harness.h
/// @brief The generic tests every stage and chain runs from C1 (PLAN.md section 10, C0b).
//
// Copyright 2026 Timothy Place
//
// Each takes a stage's configuration and returns a GoogleTest AssertionResult that names what
// broke. They drive the stage through its own run, with its own state and workspace, as a chain
// will; the input is a deterministic pseudo-random signal. For an interleaved port of any
// sample format, and a spectrum, whose coefficients are pairs of the format's values; planar
// ports join when their stages do.
//
//   reset_ignores_storage    storage filled with garbage then reset, and zeroed then reset,
//                            give bit-equal output (D49)
//   counts_are_exact         outputs_for is what run writes, frames_needed is the smallest n
//                            that writes k, max_outputs_for is never exceeded (PLAN.md 3.2),
//                            and what n frames write from reset is outputs_from_rest(n)
//   arrival_numbers_hold     input_group, max_shortfall, max_lead and output_quantum by
//                            counting, and the law of section 3.2 for every divisor of the group
//   splitting_is_bit_exact    any split into calls of one input gives bit-identical output
//
// A stage with a key or controls is driven with them: each check takes the signals the test
// gives, one function from a frame's index to each entry's value (`signals(...)`, a key's every
// channel given its function's value), so every check above runs such a stage as a chain will.
// Five more are its own (docs/design/control.md 3.11), and one is an event's (4.2):
//
//   steady_control_is_its_design   a control that does not move against a stage the test makes
//                                  for that value, within a bound the test gives
//   held_is_run_repeating          run_held is run with every control repeating its last value,
//                                  or its rest value before any frame, and every key silent
//   wild_control_is_clamped        a control outside its range, or not a number: the output is
//                                  finite, and is the output for the control clamped
//   events_are_exact_at_a_split    an event applied after frame k, the call split there, gives
//                                  the same bits however the frames either side are divided

#ifndef CATENAE_TESTS_SUPPORT_CATENAE_TEST_HARNESS_H
#define CATENAE_TESTS_SUPPORT_CATENAE_TEST_HARNESS_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <numeric>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "audio_path.h"
#include "catenae/chain.h"
#include "catenae/ratio.h"
#include "catenae/sample_format.h"
#include "catenae/span.h"
#include "catenae/stage_traits.h"

namespace catenae_test {

    /// Whether a value is a spectrum's coefficient, and the part it pairs.
    template <typename V>
    struct complex_parts : std::false_type {};

    template <typename T>
    struct complex_parts<catenae::complex<T>> : std::true_type {
        using part = T;
    };

    /// A deterministic signal: xorshift32 mapped into the format.
    class signal {
      public:
        explicit signal(std::uint32_t seed) noexcept
        : m_state(seed == 0 ? 0x9E3779B9u : seed) {}

        template <typename V>
        V next() noexcept {
            if constexpr (complex_parts<V>::value) { // a coefficient: two values, re then im
                using part   = typename complex_parts<V>::part;
                const part r = next<part>();
                return V{r, next<part>()};
            }
            else {
                m_state ^= m_state << 13;
                m_state ^= m_state >> 17;
                m_state ^= m_state << 5;
                if constexpr (std::is_floating_point<V>::value) {
                    return static_cast<V>(static_cast<double>(m_state) / 2147483648.0 - 1.0);
                }
                else {
                    return static_cast<V>(m_state);
                }
            }
        }

      private:
        std::uint32_t m_state;
    };

    /// A stage's controls, the test's functions for them: one from a frame's index to each
    /// control's value, in the stage's list's order. `no_controls` for a stage that takes none.
    template <typename... F>
    struct control_signals {
        std::tuple<F...> functions;
    };

    using no_controls = control_signals<>;

    /// The signals of a stage's controls, each a function of a frame's index.
    template <typename... F>
    control_signals<F...> signals(F... functions) {
        return control_signals<F...>{std::tuple<F...>(functions...)};
    }

    /// The value type of each of a stage's controls, in its list's order.
    template <typename List>
    struct control_values;

    template <typename... St, typename... P>
    struct control_values<catenae::control_list<catenae::control_at<St, P>...>> {
        using type = std::tuple<typename P::value_type...>;
    };

    /// Each entry's values a frame and whether it is a key, in a stage's list's order: a key
    /// reads its channels' values a frame, and is silent in a held run.
    template <typename List>
    struct entry_shape {
        static constexpr std::array<std::size_t, 1> widths = {{1}};
        static constexpr std::array<bool, 1>        keys   = {{false}};
    };

    template <typename... St, typename... P>
    struct entry_shape<catenae::control_list<catenae::control_at<St, P>...>> {
        static constexpr std::array<std::size_t, sizeof...(P) + 1> widths = {{P::values_per_frame..., 1}};
        static constexpr std::array<bool, sizeof...(P) + 1>        keys   = {
            {std::is_same<typename P::unit_type, catenae::key_kind>::value..., false}};
    };

    /// Whether `Name` finds one entry of a list alone, as a caller's `backing<Name>` has to.
    template <typename Name, typename List>
    inline constexpr bool finds_one = catenae::detail::entries_named<Name, List>::k_count == 1;

    /// What a caller names an entry by: its stage's type or name where that finds it alone, and the
    /// name of the innermost holder that does otherwise.
    template <typename Entry, typename List, bool = finds_one<typename Entry::stage_type, List>>
    struct one_name {
        using type = typename Entry::stage_type;
    };

    template <typename Name, typename Entry, typename List>
    struct one_name<catenae::detail::backing_under<Name, Entry>, List, false> {
        using inner = typename one_name<Entry, List>::type;
        using type  = std::conditional_t<finds_one<inner, List>, inner, Name>;
    };

    /// A stage's backings, in its list's order: one vector of each entry's values, filled with the
    /// test's byte and sized by the stage's `backing_sizes()` (a holder) or `backing_size()` (its
    /// own), and the reset that gives each to the stage that names it.
    template <typename List>
    struct backing_store {
        template <typename Stage, typename State>
        void reset(const Stage& configuration, State& st, unsigned char) {
            catenae::stage_traits<Stage>::reset(configuration, st);
        }
    };

    template <typename... Es>
    struct backing_store<catenae::backing_list<Es...>> {
        std::tuple<std::vector<typename Es::value_type>...> values;

        template <typename Stage, typename State>
        void reset(const Stage& configuration, State& st, unsigned char fill) {
            if constexpr (sizeof...(Es) == 0) {
                static_cast<void>(fill);
                catenae::stage_traits<Stage>::reset(configuration, st);
            }
            else {
                const auto sizes = catenae::detail::backing_sizes_of(configuration);
                reset_at(configuration, st, fill, sizes, std::index_sequence_for<Es...>{});
            }
        }

      private:
        template <typename Stage, typename State, typename Sizes, std::size_t... I>
        void reset_at(const Stage& configuration, State& st, unsigned char fill, const Sizes& sizes,
                      std::index_sequence<I...>) {
            ((std::get<I>(values).assign(sizes[I], typename Es::value_type{}),
              std::memset(std::get<I>(values).data(), fill, sizes[I] * sizeof(typename Es::value_type))),
             ...);
            if constexpr (catenae::stage_traits<Stage>::owns_backing) {
                configuration.reset(st, catenae::span<typename Es::value_type...>(std::get<I>(values)...));
            }
            else {
                configuration.reset_backings(
                    st, catenae::backing<typename one_name<Es, catenae::backing_list<Es...>>::type>(
                            std::get<I>(values))...);
            }
        }
    };

    /// One stage, its memory, and the counts it has written: what each test drives. A stage with
    /// a key or controls is driven with `Signals`, each entry's value at a frame of the input its
    /// function's at that frame's index, a key's on each of its channels.
    template <typename Stage, typename Signals = no_controls>
    class driver {
      public:
        using traits                              = catenae::stage_traits<Stage>;
        using state                               = typename traits::state;
        using workspace                           = typename traits::workspace;
        using value_type                          = typename traits::input_port::value_type;
        using out_value                           = typename traits::output_port::value_type;
        using controls                            = typename control_values<typename traits::controls>::type;
        static constexpr std::size_t in_channels  = traits::input_port::values_per_frame;
        static constexpr std::size_t out_channels = traits::output_port::values_per_frame;
        static constexpr std::size_t k_controls   = std::tuple_size<controls>::value;

        /// The stage, its state filled with `fill` and then reset.
        driver(const Stage& configuration, unsigned char fill, const Signals& sig = Signals{}) noexcept
        : m_configuration(configuration)
        , m_signals(sig) {
            static_assert(std::tuple_size<decltype(sig.functions)>::value == k_controls,
                          "a stage with a key or controls is driven with one signal for each, signals(...)");
            std::memset(&m_state, fill, sizeof(state));
            std::memset(&m_workspace, fill, sizeof(workspace));
            // Each backing filled as the state is: the reset brings it to rest, a stage's own or
            // every one a holder's members take.
            m_backings.reset(m_configuration, m_state, fill);
        }

        driver(const driver&)            = delete; // a state that views a backing is not copied
        driver& operator=(const driver&) = delete;

        const state& current() const noexcept {
            return m_state;
        }

        /// The state, for an event.
        state& current() noexcept {
            return m_state;
        }

        const Stage& configuration() const noexcept {
            return m_configuration;
        }

        /// Runs n frames of input; appends what the stage writes to `out` and returns its count.
        /// The output has room for the larger of max_outputs_for and outputs_for, so that a
        /// stage whose bound is wrong is caught by the count test rather than overrunning it.
        std::size_t run(const std::vector<value_type>& in, std::size_t from, std::size_t n,
                        std::vector<out_value>& out) {
            return run_as(in, from, n, out, false);
        }

        /// The same through run_held: every control held.
        std::size_t run_held(const std::vector<value_type>& in, std::size_t from, std::size_t n,
                             std::vector<out_value>& out) {
            return run_as(in, from, n, out, true);
        }

      private:
        std::size_t run_as(const std::vector<value_type>& in, std::size_t from, std::size_t n,
                           std::vector<out_value>& out, bool held) {
            const std::size_t room = std::max(Stage::max_outputs_for(n), m_configuration.outputs_for(m_state, n));
            m_scratch.assign(room * out_channels, out_value{});
            const catenae::span<const value_type> view(in.data() + from * in_channels, n * in_channels);
            const catenae::span<out_value>        into(m_scratch.data(), room * out_channels);
            std::size_t                           written = 0;
            if constexpr (k_controls == 0) {
                static_cast<void>(held);
                written = catenae_test::on_audio_path(
                    [&]() noexcept { return m_configuration.run(m_state, m_workspace, view, into); });
            }
            else {
                fill_controls(from, n, std::make_index_sequence<k_controls>{});
                written = catenae_test::on_audio_path([&]() noexcept {
                    return held ? m_configuration.run_held(m_state, m_workspace, view, into)
                                : call(view, into, std::make_index_sequence<k_controls>{});
                });
            }
            out.insert(out.end(), m_scratch.begin(),
                       m_scratch.begin() + static_cast<std::ptrdiff_t>(written * out_channels));
            return written;
        }

        template <std::size_t... K>
        void fill_controls(std::size_t from, std::size_t n, std::index_sequence<K...>) {
            (fill_one<K>(from, n), ...);
        }

        template <std::size_t K>
        void fill_one(std::size_t from, std::size_t n) {
            constexpr std::size_t w      = entry_shape<typename traits::controls>::widths[K];
            auto&                 values = std::get<K>(m_values);
            values.resize(n * w);
            for (std::size_t f = 0; f < n; ++f) {
                for (std::size_t c = 0; c < w; ++c) {
                    values[(f * w) + c] = std::get<K>(m_signals.functions)(from + f);
                }
            }
        }

        template <std::size_t... K>
        std::size_t call(catenae::span<const value_type> in, catenae::span<out_value> out,
                         std::index_sequence<K...>) noexcept {
            return m_configuration.run(m_state, m_workspace, in, out,
                                       catenae::span<const std::tuple_element_t<K, controls>>(
                                           std::get<K>(m_values).data(), std::get<K>(m_values).size())...);
        }

        template <typename Tuple>
        struct vectors_of;

        template <typename... V>
        struct vectors_of<std::tuple<V...>> {
            using type = std::tuple<std::vector<V>...>;
        };

        Stage                                    m_configuration;
        Signals                                  m_signals;
        state                                    m_state;
        workspace                                m_workspace;
        std::vector<out_value>                   m_scratch;
        backing_store<typename traits::backings> m_backings; ///< every backing the stage takes
        typename vectors_of<controls>::type      m_values;
    };

    /// Input of `frames` frames for a stage.
    template <typename Stage>
    std::vector<typename driver<Stage>::value_type> input_for(std::size_t frames, std::uint32_t seed) {
        signal                                          s(seed);
        std::vector<typename driver<Stage>::value_type> in(frames * driver<Stage>::in_channels);
        for (auto& v : in) {
            v = s.next<typename driver<Stage>::value_type>();
        }
        return in;
    }

    /// Call sizes from 0 to `largest` frames, summing to `total`.
    inline std::vector<std::size_t> splits(std::size_t total, std::size_t largest, std::uint32_t seed) {
        signal                   s(seed);
        std::vector<std::size_t> sizes;
        std::size_t              done = 0;
        while (done < total) {
            const std::size_t n = std::min<std::size_t>(s.next<std::uint32_t>() % (largest + 1), total - done);
            sizes.push_back(n);
            done += n;
        }
        return sizes;
    }

    template <typename V>
    bool bit_equal(const std::vector<V>& a, const std::vector<V>& b) {
        return a.size() == b.size() && (a.empty() || std::memcmp(a.data(), b.data(), a.size() * sizeof(V)) == 0);
    }

    /// Storage filled with garbage then reset, and zeroed then reset, give bit-equal output (D49).
    /// Three garbage patterns, since one can hide a forgotten member: 0xA5 bytes are a float of
    /// about -3e-16, lost beside a signal near 1, where 0x5A bytes are 2e16 and 0xFF a NaN.
    template <typename Stage, typename Signals = no_controls>
    ::testing::AssertionResult reset_ignores_storage(const Stage& configuration, std::size_t frames = 1000,
                                                     const Signals& sig = Signals{}) {
        const auto                                     in    = input_for<Stage>(frames, 1);
        const auto                                     sizes = splits(frames, 97, 2);
        std::vector<typename driver<Stage>::out_value> from_zero;
        driver<Stage, Signals>                         zero(configuration, 0x00, sig);
        std::size_t                                    at = 0;
        for (const std::size_t n : sizes) {
            zero.run(in, at, n, from_zero);
            at += n;
        }
        for (const unsigned fill : {0xA5u, 0x5Au, 0xFFu}) {
            std::vector<typename driver<Stage>::out_value> from_garbage;
            driver<Stage, Signals> garbage(configuration, static_cast<unsigned char>(fill), sig);
            at = 0;
            for (const std::size_t n : sizes) {
                garbage.run(in, at, n, from_garbage);
                at += n;
            }
            if (!bit_equal(from_garbage, from_zero)) {
                return ::testing::AssertionFailure()
                       << "a state reset over bytes of " << fill << " and one reset over zero write different output";
            }
        }
        return ::testing::AssertionSuccess();
    }

    /// outputs_for is exact, frames_needed is smallest, max_outputs_for is never exceeded, and
    /// outputs_from_rest is what the frames so far wrote from reset.
    template <typename Stage, typename Signals = no_controls>
    ::testing::AssertionResult counts_are_exact(const Stage& configuration, std::size_t frames = 2000,
                                                const Signals& sig = Signals{}) {
        const auto                                     in = input_for<Stage>(frames, 3);
        std::vector<typename driver<Stage>::out_value> out;
        driver<Stage, Signals>                         d(configuration, 0, sig);
        std::size_t                                    at    = 0;
        std::size_t                                    total = 0;
        for (const std::size_t n : splits(frames, 150, 4)) {
            for (std::size_t k = 0; k <= 40; ++k) {
                const std::size_t need = configuration.frames_needed(d.current(), k);
                if (configuration.outputs_for(d.current(), need) < k
                    || (need > 0 && configuration.outputs_for(d.current(), need - 1) >= k)) {
                    return ::testing::AssertionFailure()
                           << "frames_needed(" << k << ") = " << need << " is not the smallest n that writes " << k;
                }
            }
            const std::size_t predicted = configuration.outputs_for(d.current(), n);
            const std::size_t written   = d.run(in, at, n, out);
            at += n;
            if (written != predicted) {
                return ::testing::AssertionFailure()
                       << "outputs_for(" << n << ") said " << predicted << ", run wrote " << written;
            }
            if (written > Stage::max_outputs_for(n)) {
                return ::testing::AssertionFailure() << "run wrote " << written << " frames for " << n
                                                     << ", above max_outputs_for " << Stage::max_outputs_for(n);
            }
            total += written;
            if (total != catenae::stage_traits<Stage>::outputs_from_rest(at)) {
                return ::testing::AssertionFailure()
                       << at << " frames from reset wrote " << total << ", outputs_from_rest says "
                       << catenae::stage_traits<Stage>::outputs_from_rest(at);
            }
        }
        return ::testing::AssertionSuccess();
    }

    /// The output count after N frames from reset, fed in calls of q frames, for N up to `horizon`.
    template <typename Stage, typename Signals = no_controls>
    std::vector<std::size_t> counts_by(const Stage& configuration, std::size_t q, std::size_t horizon,
                                       const Signals& sig = Signals{}) {
        const auto                                     in = input_for<Stage>(horizon, 5);
        std::vector<typename driver<Stage>::out_value> out;
        driver<Stage, Signals>                         d(configuration, 0, sig);
        std::vector<std::size_t>                       counts(horizon / q + 1, 0);
        std::size_t                                    total = 0;
        for (std::size_t call = 0; (call + 1) * q <= horizon; ++call) {
            total += d.run(in, call * q, q, out);
            counts[call + 1] = total;
        }
        return counts;
    }

    /// N L/M as a ratio: the output frames owed after N input frames.
    inline catenae::ratio owed(std::size_t n, catenae::ratio l_m) {
        return catenae::reduce(catenae::ratio{static_cast<std::uint32_t>(n), 1} * l_m);
    }

    /// The law's scale at calls of q frames, a divisor of the group (PLAN.md section 3.2):
    /// (group - q) / (group - 1), and 0 when q is the whole group.
    inline catenae::ratio law_scale(std::size_t group, std::size_t q) {
        if (group == 1) {
            return catenae::ratio{0, 1};
        }
        return catenae::reduce(
            catenae::ratio{static_cast<std::uint32_t>(group - q), static_cast<std::uint32_t>(group - 1)});
    }

    /// The smallest n with O(kn) = kn L/M for every k up to the horizon, counted frame by frame.
    template <typename Stage, typename Signals = no_controls>
    std::size_t observed_group(const Stage& configuration, std::size_t horizon, const Signals& sig = Signals{}) {
        const auto unit = catenae_test::counts_by(configuration, 1, horizon, sig);
        for (std::size_t n = 1; n <= horizon; ++n) {
            bool holds = true;
            for (std::size_t kn = n; kn <= horizon && holds; kn += n) {
                holds = catenae::ratio{static_cast<std::uint32_t>(unit[kn]), 1}
                        == owed(kn, catenae::stage_traits<Stage>::rate_ratio);
            }
            if (holds) {
                return n;
            }
        }
        return 0;
    }

    /// What counting finds at calls of q frames: the worst trail and lead, and the greatest
    /// common divisor of the counts the calls write.
    struct arrival {
        catenae::ratio trail;
        catenae::ratio lead;
        std::size_t    quantum;
    };

    template <typename Stage, typename Signals = no_controls>
    arrival arrival_at(const Stage& configuration, std::size_t q, std::size_t horizon, const Signals& sig = Signals{}) {
        const auto by_q  = catenae_test::counts_by(configuration, q, horizon, sig);
        arrival    found = {{0, 1}, {0, 1}, 0};
        for (std::size_t call = 1; call < by_q.size(); ++call) {
            const catenae::ratio have{static_cast<std::uint32_t>(by_q[call]), 1};
            const catenae::ratio due = owed(call * q, catenae::stage_traits<Stage>::rate_ratio);
            found.trail              = have < due && due - have > found.trail ? due - have : found.trail;
            found.lead               = have > due && have - due > found.lead ? have - due : found.lead;
            found.quantum            = std::gcd(found.quantum, by_q[call] - by_q[call - 1]);
        }
        return found;
    }

    /// The greatest common divisor of the counts of calls of random size: the tightest quantum.
    template <typename Stage, typename Signals = no_controls>
    std::size_t observed_quantum(const Stage& configuration, std::size_t horizon, const Signals& sig = Signals{}) {
        const auto                                     in = input_for<Stage>(horizon, 6);
        std::vector<typename driver<Stage>::out_value> out;
        driver<Stage, Signals>                         d(configuration, 0, sig);
        std::size_t                                    at = 0, quantum = 0;
        for (const std::size_t n : splits(horizon, 3 * catenae::stage_traits<Stage>::input_group + 1, 7)) {
            quantum = std::gcd(quantum, d.run(in, at, n, out));
            at += n;
        }
        return quantum;
    }

    /// The bound on trail and lead at calls of q frames. A stage's is its published numbers by
    /// the law; a chain's is its stages' composed at q (PLAN.md section 4: a chain is composed
    /// through, so its own numbers scaled by the law are not its bound at q).
    template <typename Stage>
    std::pair<catenae::ratio, catenae::ratio> bound_at(std::size_t q) {
        using traits = catenae::stage_traits<Stage>;
        if constexpr (catenae::is_chain<Stage>::value) {
            const auto leaves = catenae::detail::leaves_of<Stage>::get();
            const auto pace   = catenae::detail::composed_pace(leaves.data(), leaves.size(), q);
            return {pace.shortfall, pace.lead};
        }
        else {
            const auto scale = law_scale(traits::input_group, q);
            return {traits::max_shortfall * scale, traits::max_lead * scale};
        }
    }

    /// The law at one divisor q of the group: the trail and lead within the bound at q, every
    /// count a multiple of output_quantum, and, frame by frame and when `exact`, the published
    /// numbers reached.
    template <typename Stage, typename Signals = no_controls>
    ::testing::AssertionResult law_holds_at(const Stage& configuration, std::size_t q, std::size_t horizon, bool exact,
                                            const Signals& sig = Signals{}) {
        using traits        = catenae::stage_traits<Stage>;
        const arrival found = catenae_test::arrival_at(configuration, q, horizon, sig);
        const auto    bound = bound_at<Stage>(q);
        const auto    print = [](catenae::ratio r) { return std::to_string(r.up) + "/" + std::to_string(r.down); };
        if (found.trail > bound.first || found.lead > bound.second) {
            return ::testing::AssertionFailure()
                   << "at calls of " << q << " frames the output trails by " << print(found.trail) << " and leads by "
                   << print(found.lead) << ", beyond the law's bound";
        }
        if (q == 1 && exact && (found.trail != traits::max_shortfall || found.lead != traits::max_lead)) {
            return ::testing::AssertionFailure()
                   << "frame by frame the worst trail is " << print(found.trail) << " and lead " << print(found.lead)
                   << ", not the published max_shortfall and max_lead";
        }
        if (found.quantum % traits::output_quantum != 0) {
            return ::testing::AssertionFailure()
                   << "a call wrote a count that is not a multiple of output_quantum " << traits::output_quantum;
        }
        return ::testing::AssertionSuccess();
    }

    /// The arrival numbers by counting (PLAN.md section 3.2): input_group, the law at every
    /// divisor of the group, and output_quantum. `exact` also requires the published shortfall,
    /// lead and quantum to be the tightest true values, not only bounds that hold.
    template <typename Stage, typename Signals = no_controls>
    ::testing::AssertionResult arrival_numbers_hold(const Stage& configuration, bool exact, std::size_t groups = 64,
                                                    const Signals& sig = Signals{}) {
        using traits              = catenae::stage_traits<Stage>;
        const std::size_t group   = traits::input_group;
        const std::size_t horizon = group * groups;
        const std::size_t counted = catenae_test::observed_group(configuration, horizon, sig);
        if (counted != group) {
            return ::testing::AssertionFailure() << "input_group is " << group << ", counting finds " << counted;
        }
        for (std::size_t q = 1; q <= group; ++q) {
            if (group % q == 0) {
                const auto at_q = catenae_test::law_holds_at(configuration, q, horizon, exact, sig);
                if (!at_q) {
                    return at_q;
                }
            }
        }
        if (exact && catenae_test::observed_quantum(configuration, horizon, sig) != traits::output_quantum) {
            return ::testing::AssertionFailure()
                   << "calls write multiples of " << catenae_test::observed_quantum(configuration, horizon, sig)
                   << ", not of the published output_quantum " << traits::output_quantum;
        }
        return ::testing::AssertionSuccess();
    }

    /// Any split into calls of one input gives bit-identical output.
    template <typename Stage, typename Signals = no_controls>
    ::testing::AssertionResult splitting_is_bit_exact(const Stage& configuration, std::size_t frames = 1500,
                                                      const Signals& sig = Signals{}) {
        const auto                                     in = input_for<Stage>(frames, 8);
        std::vector<typename driver<Stage>::out_value> whole;
        // Its own scope, so its state and workspace are gone before a split driver's: a 1920-frame
        // STFT pair's are 33 KB, and two at once pass the M4's and M33's 64 KB stack.
        {
            driver<Stage, Signals> once(configuration, 0, sig);
            once.run(in, 0, frames, whole);
        }
        for (std::uint32_t seed = 10; seed < 16; ++seed) {
            std::vector<typename driver<Stage>::out_value> pieces;
            driver<Stage, Signals>                         d(configuration, 0, sig);
            std::size_t                                    at = 0;
            for (const std::size_t n : splits(frames, seed * 7, seed)) {
                d.run(in, at, n, pieces);
                at += n;
            }
            // The whole call may hold back what a split one has written, or the reverse: compare
            // what both wrote.
            const std::size_t common = std::min(whole.size(), pieces.size());
            if (std::memcmp(whole.data(), pieces.data(), common * sizeof(whole[0])) != 0) {
                return ::testing::AssertionFailure() << "split pattern " << seed << " writes different output";
            }
        }
        return ::testing::AssertionSuccess();
    }

    template <typename... F, typename... L, std::size_t... K>
    auto limited_of(const control_signals<F...>& sig, const std::tuple<L...>& limit, std::index_sequence<K...>) {
        return catenae_test::signals(
            [f = std::get<K>(sig.functions), l = std::get<K>(limit)](std::size_t i) { return l(f(i)); }...);
    }

    /// The signals `sig` with each value passed through its control's function of `limit`.
    template <typename... F, typename... L>
    auto limited(const control_signals<F...>& sig, const std::tuple<L...>& limit) {
        static_assert(sizeof...(F) == sizeof...(L), "one clamp for each control");
        return catenae_test::limited_of(sig, limit, std::index_sequence_for<F...>{});
    }

    /// Whether every value of an output is finite.
    template <typename V>
    bool all_finite(const std::vector<V>& values) {
        if constexpr (std::is_floating_point<V>::value) {
            for (const V v : values) {
                if (!std::isfinite(v)) {
                    return false;
                }
            }
        }
        return true;
    }

    /// The output of `frames` frames of input from reset, in calls of the sizes `sizes` gives.
    template <typename Stage, typename Signals>
    std::vector<typename driver<Stage>::out_value> output_of(const Stage& configuration, const Signals& sig,
                                                             std::size_t frames, std::uint32_t seed,
                                                             std::size_t largest) {
        const auto                                     in = input_for<Stage>(frames, seed);
        std::vector<typename driver<Stage>::out_value> out;
        driver<Stage, Signals>                         d(configuration, 0, sig);
        std::size_t                                    at = 0;
        for (const std::size_t n : splits(frames, largest, seed + 1)) {
            d.run(in, at, n, out);
            at += n;
        }
        return out;
    }

    /// A control that does not move: the stage under the constant signals `steady_signals` against
    /// `reference`, the stage the test makes for those values, within `bound` (0: the same bits).
    template <typename Stage, typename Signals, typename Reference>
    ::testing::AssertionResult steady_control_is_its_design(const Stage& configuration, const Signals& steady_signals,
                                                            const Reference& reference, double bound,
                                                            std::size_t frames = 1500) {
        const auto controlled = catenae_test::output_of(configuration, steady_signals, frames, 21, 97);
        const auto designed   = catenae_test::output_of(reference, no_controls{}, frames, 21, 97);
        if (controlled.size() != designed.size()) {
            return ::testing::AssertionFailure() << "the controlled stage wrote " << controlled.size()
                                                 << " values, the designed one " << designed.size();
        }
        for (std::size_t i = 0; i < controlled.size(); ++i) {
            const double d = static_cast<double>(controlled[i]) - static_cast<double>(designed[i]);
            if (!(d <= bound && -d <= bound)) {
                return ::testing::AssertionFailure() << "under a control that does not move, value " << i << " is " << d
                                                     << " from the designed stage's, beyond " << bound;
            }
        }
        return ::testing::AssertionSuccess();
    }

    /// The signals `sig` held after k frames, as a held run takes them: a control repeating its
    /// value at frame k - 1, a key silent.
    template <typename Stage, typename... F, std::size_t... J>
    auto held_after(const control_signals<F...>& sig, std::size_t k, std::index_sequence<J...>) {
        using shape = entry_shape<typename catenae::stage_traits<Stage>::controls>;
        return catenae_test::signals([f = std::get<J>(sig.functions), k](std::size_t i) {
            if constexpr (shape::keys[J]) {
                return i < k ? f(i) : decltype(f(i)){};
            }
            else {
                return f(i < k ? i : k - 1);
            }
        }...);
    }

    /// The held form: from reset, run_held is run with each control at its rest value (the
    /// constant signals `rest`, a key's 0); after k frames of `moving`, it is run with each
    /// control at its value at frame k - 1 and each key silent.
    template <typename Stage, typename Signals, typename Rest>
    ::testing::AssertionResult held_is_run_repeating(const Stage& configuration, const Signals& moving,
                                                     const Rest& rest, std::size_t frames = 600) {
        const auto in = input_for<Stage>(frames, 31);
        {
            std::vector<typename driver<Stage>::out_value> held, repeated;
            driver<Stage, Signals>                         h(configuration, 0, moving);
            driver<Stage, Rest>                            r(configuration, 0, rest);
            h.run_held(in, 0, frames, held);
            r.run(in, 0, frames, repeated);
            if (!bit_equal(held, repeated)) {
                return ::testing::AssertionFailure() << "run_held from reset is not run with every control at rest";
            }
        }
        for (const std::size_t k : {std::size_t{1}, frames / 3, frames - 1}) {
            const auto last = catenae_test::held_after<Stage>(
                moving, k, std::make_index_sequence<std::tuple_size<decltype(moving.functions)>::value>{});
            std::vector<typename driver<Stage>::out_value> held, repeated;
            driver<Stage, Signals>                         h(configuration, 0, moving);
            driver<Stage, decltype(last)>                  r(configuration, 0, last);
            h.run(in, 0, k, held);
            h.run_held(in, k, frames - k, held);
            r.run(in, 0, k, repeated);
            r.run(in, k, frames - k, repeated);
            if (!bit_equal(held, repeated)) {
                return ::testing::AssertionFailure()
                       << "after " << k
                       << " frames, run_held is not run with every control repeating its last value and every "
                          "key silent";
            }
        }
        return ::testing::AssertionSuccess();
    }

    /// A control outside its range, or not a number (the signals `wild`): the output is finite,
    /// and is the output for each control passed through its function of `clamps`, bit for bit.
    template <typename Stage, typename Signals, typename... L>
    ::testing::AssertionResult wild_control_is_clamped(const Stage& configuration, const Signals& wild,
                                                       const std::tuple<L...>& clamps, std::size_t frames = 1500) {
        const auto clamped = catenae_test::limited(wild, clamps);
        const auto raw     = catenae_test::output_of(configuration, wild, frames, 41, 97);
        const auto tamed   = catenae_test::output_of(configuration, clamped, frames, 41, 97);
        if (!all_finite(raw)) {
            return ::testing::AssertionFailure() << "a control out of range or not a number made the output not finite";
        }
        if (!bit_equal(raw, tamed)) {
            return ::testing::AssertionFailure() << "a control out of range is not the control clamped";
        }
        return ::testing::AssertionSuccess();
    }

    /// Runs frames [from, to) of `in` through `d` in calls of `size` frames, 0 being one call of
    /// all of them.
    template <typename Driver, typename In, typename Out>
    void run_in_calls(Driver& d, const In& in, std::size_t from, std::size_t to, std::size_t size, Out& out) {
        for (std::size_t at = from; at < to;) {
            const std::size_t n = size == 0 ? to - at : std::min(size, to - at);
            d.run(in, at, n, out);
            at += n;
        }
    }


    /// The output of `frames` frames with `event` applied after frame k, in calls of `before`
    /// frames ahead of it and `after` from it.
    template <typename Stage, typename Signals, typename In, typename Event>
    std::vector<typename driver<Stage>::out_value>
    output_with_event(const Stage& configuration, const Signals& sig, const In& in, std::size_t frames, std::size_t k,
                      std::size_t before, std::size_t after, const Event& event) {
        std::vector<typename driver<Stage>::out_value> out;
        driver<Stage, Signals>                         d(configuration, 0, sig);
        catenae_test::run_in_calls(d, in, 0, k, before, out);
        event(d.configuration(), d.current());
        catenae_test::run_in_calls(d, in, k, frames, after, out);
        return out;
    }


    /// Whether one event, applied after each of four frames, gives the same bits in every
    /// division of the frames around it into calls.
    template <typename Stage, typename Signals, typename In, typename Event>
    ::testing::AssertionResult event_is_exact_at_a_split(const Stage& configuration, const Signals& sig, const In& in,
                                                         std::size_t frames, const Event& event) {
        constexpr std::array<std::size_t, 5> sizes{0, 96, 1, 7, 64};
        for (const std::size_t k : {std::size_t{0}, std::size_t{1}, frames / 3, frames - 1}) {
            const auto first = catenae_test::output_with_event(configuration, sig, in, frames, k, 0, 0, event);
            for (const std::size_t before : sizes) {
                for (const std::size_t after : sizes) {
                    if (!bit_equal(
                            catenae_test::output_with_event(configuration, sig, in, frames, k, before, after, event),
                            first)) {
                        return ::testing::AssertionFailure()
                               << "an event after frame " << k << " gives other bits in calls of " << before
                               << " frames before it and " << after << " after";
                    }
                }
            }
        }
        return ::testing::AssertionSuccess();
    }


    /// An event between calls: applied after frame k, the call split there, the output is the
    /// same bits however the frames before k and after it are divided into calls. `events` holds
    /// functions of the configuration and the state, each one event.
    template <typename Stage, typename... E, typename Signals = no_controls>
    ::testing::AssertionResult events_are_exact_at_a_split(const Stage& configuration, const std::tuple<E...>& events,
                                                           const Signals& sig = Signals{}, std::size_t frames = 400) {
        const auto                 in     = input_for<Stage>(frames, 51);
        ::testing::AssertionResult result = ::testing::AssertionSuccess();
        std::apply(
            [&](const E&... each) {
                static_cast<void>(
                    ((result = catenae_test::event_is_exact_at_a_split(configuration, sig, in, frames, each),
                      static_cast<bool>(result))
                     && ...));
            },
            events);
        return result;
    }

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_CATENAE_TEST_HARNESS_H
