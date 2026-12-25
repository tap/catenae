// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/together4): what the programs here share: the fourth
// sketch's stage (../fourth) served by the exchange (../exchange4), as a host would have the two.
// Two channels to two, at most three partitions a path. Not library code.
//
//   control_side   the control thread's part: a free slot found, a response designed into it, the
//                  design posted; now and then a design of no path, which views no slot, or one it
//                  holds posted again
//   callback()     the audio thread's part, right and in the forms a caller can still write
//   bare, chained, paired   what runs: the stage; gain | steady{stage}; one stage over two states,
//                  their calls of different lengths
//   run_threads(), run_turns()   the two sides on two threads, and on one, turn by turn
//   replay()       the run again on one thread, no exchange, each design in a table of its own,
//                  set before the call it was set before: every value is compared by its bits
//
// The last bin after each table holds the design's index, so the audio thread knows which design
// it was given by reading the table, which the exchange has to have ordered.

#ifndef CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_TOGETHER4_TOGETHER4_H
#define CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_TOGETHER4_TOGETHER4_H

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

#include "catenae/chain.h"
#include "catenae/gain.h"
#include "catenae/steady.h"
#include "exchange4.h"
#include "partitioned_fir_sketch4.h"

namespace together4 {

    using sketch4::change;
    using sketch4::take_up;

    using bin = catenae::complex<float>;

    constexpr std::size_t k_ch   = 2; ///< channels in, and out
    constexpr std::size_t k_most = 3; ///< the partitions a path a ring is bound for

    template <std::size_t Hop, change Change, take_up When>
    using convolver = sketch4::partitioned_fir<float, k_ch, k_ch, Hop, Change, When>;

    /// Numbers from a seed, one generator a thread: xorshift.
    struct numbers {
        std::uint32_t x;

        std::uint32_t next() noexcept {
            x ^= x << 13;
            x ^= x >> 17;
            x ^= x << 5;
            return x;
        }

        std::uint32_t below(std::uint32_t n) noexcept {
            return next() % n;
        }

        float sample() noexcept {
            return static_cast<float>(static_cast<std::int32_t>(next())) * (1.0f / 2147483648.0f);
        }
    };


    // The designs.

    /// A design of no path views no slot. Each has an address of its own here, never read.
    inline std::vector<bin> g_nothing(std::size_t{1} << 15);

    inline bool is_silence(std::uint32_t index) noexcept {
        return index % 16u == 7u;
    }

    /// Design `index`'s taps: 0 every path the longest; else each path none to three partitions.
    template <std::size_t Hop>
    std::array<std::vector<float>, k_ch * k_ch> response_of(std::uint32_t index) {
        std::array<std::vector<float>, k_ch * k_ch> h;
        numbers                                     from{index * 2654435761u + 0x9E3779B9u};
        for (std::vector<float>& path : h) {
            const std::size_t n = index == 0u ? 3 * Hop * k_most : from.below(3 * Hop * k_most + 1);
            const bool        absent = index != 0u && from.below(5u) == 0u;
            path.resize(absent || is_silence(index) ? 0 : n);
            float level = 0.25f;
            for (float& v : path) {
                v = from.sample() * level;
                level *= 0.998f;
            }
        }
        return h;
    }

    /// Storage for `count` tables of the longest response, each with its design's index after it.
    template <typename Design>
    class table_store {
      public:
        static constexpr std::size_t k_longest = k_most * Design::partition;
        static constexpr std::size_t k_bins =
            Design::table_size_for({k_longest, k_longest, k_longest, k_longest});

        explicit table_store(std::size_t count)
        : m_bins(count * (k_bins + 1)) {}

        /// Design `index` into table `at`, not a number first, so that what is read too soon or
        /// past the design's end is one.
        Design write(std::size_t at, std::uint32_t index) {
            bin* const table = m_bins.data() + at * (k_bins + 1);
            for (std::size_t b = 0; b < k_bins; ++b) {
                table[b].re = std::numeric_limits<float>::quiet_NaN();
                table[b].im = table[b].re;
            }
            table[k_bins].re = static_cast<float>(index);
            return design_in(catenae::span<bin>(table, k_bins), index);
        }

        /// Design `index`, of no path: silence.
        static Design silence(std::uint32_t index) {
            return design_in(catenae::span<bin>(g_nothing.data() + index, std::size_t{0}), index);
        }

        /// Which design this is, read of its table.
        static std::uint32_t index_of(const Design& d) noexcept {
            const bin* const first = g_nothing.data();
            const bin* const last  = first + g_nothing.size();
            const bool       none  = !std::less<const bin*>{}(d.data(), first) && d.data() < last;
            return none ? static_cast<std::uint32_t>(d.data() - first)
                        : static_cast<std::uint32_t>(d.data()[k_bins].re);
        }

      private:
        static Design design_in(catenae::span<bin> table, std::uint32_t index) {
            const auto h    = response_of<Design::hop>(index);
            auto       spec = typename Design::spec_type{}.with_longest_taps(k_longest);
            for (std::size_t path = 0; path < h.size(); ++path) {
                spec = spec.with_response(path / k_ch, path % k_ch,
                                          catenae::span<const float>(h[path]));
            }
            const auto made = Design::from_spec(spec, table);
            if (!made) {
                std::printf("a design was refused: %s\n", catenae::status_words(made.error()));
                std::exit(2);
            }
            return *made;
        }

        std::vector<bin> m_bins;
    };


    // The control side.

    template <typename Design, std::size_t N>
    class control_side {
      public:
        /// `past_the_slots`: a design held is posted through the exchange itself, the mistake.
        explicit control_side(sketch4::exchange<Design>& designs, bool past_the_slots = false)
        : m_designs(designs)
        , m_store(N)
        , m_past(past_the_slots) {
            m_held[0] = m_store.write(0, 0u);
        }

        const Design& first() const {
            return *m_held[0];
        }

        /// Designs `index` and posts it. @return false where no slot is free.
        bool post(std::uint32_t index, bool last) {
            if (is_silence(index)) {
                m_slots.post(m_designs, m_slots.elsewhere, table_store<Design>::silence(index));
                return true;
            }
            const std::size_t slot = m_slots.writable_slot(m_designs);
            if (slot == m_slots.none) {
                return false;
            }
            m_held[slot].reset();
            m_held[slot] = m_store.write(slot, index);
            m_slots.post(m_designs, slot, *m_held[slot]);
            const std::size_t other = (slot + 1) % N;
            if (index % 16u == 11u && !last && m_held[other]) { // one it holds, again
                if (m_past) {
                    m_designs.post(*m_held[other]);
                }
                else {
                    m_slots.post(m_designs, other, *m_held[other]);
                }
            }
            return true;
        }

      private:
        sketch4::exchange<Design>&           m_designs;
        sketch4::exchange_slots<N>           m_slots;
        table_store<Design>                  m_store;
        std::array<std::optional<Design>, N> m_held;
        bool                                 m_past;
    };


    // What runs.

    constexpr std::size_t k_input = std::size_t{1} << 14; ///< the frames the input repeats after
    constexpr std::size_t k_call  = 1024;                 ///< the most frames a call has

    inline const std::vector<float>& input() {
        static const std::vector<float> x = [] {
            std::vector<float> made((k_input + k_call) * k_ch);
            numbers            from{0x2545F491u};
            for (float& v : made) {
                v = from.sample() * 0.5f;
            }
            return made;
        }();
        return x;
    }

    inline catenae::span<const float> input_at(std::uint64_t frame, std::size_t frames) {
        return {input().data() + frame % k_input * k_ch, frames * k_ch};
    }

    /// `n` more frames at the end of `out`, to be written.
    inline catenae::span<float> more(std::vector<float>& out, std::size_t n) {
        const std::size_t at = out.size();
        out.resize(at + n * k_ch);
        return {out.data() + at, n * k_ch};
    }

    /// The stage alone.
    template <typename Stage>
    class bare {
      public:
        using stage_type = Stage;

        static constexpr const char* name = "bare";

        explicit bare(const typename Stage::design_type& first)
        : m_stage(first)
        , m_ring(m_stage.backing_size()) {
            m_stage.reset(*m_state, m_ring);
        }

        Stage& stage() noexcept {
            return m_stage;
        }

        /// `visit(state...)`, every state that runs through the stage.
        template <typename Visit>
        auto states(Visit&& visit) const {
            return visit(std::as_const(*m_state));
        }

        void run(std::size_t frames, std::vector<float>& out) {
            const std::size_t made = Stage::outputs_for(*m_state, frames);
            m_stage.run(*m_state, *m_ws, input_at(m_at, frames), more(out, made));
            m_at += frames;
        }

        void taken() noexcept {}

        /// The fewest frames a state has run.
        std::uint64_t frames() const noexcept {
            return m_at;
        }

      private:
        Stage                                  m_stage;
        std::unique_ptr<typename Stage::state> m_state = std::make_unique<typename Stage::state>();
        std::unique_ptr<typename Stage::workspace> m_ws =
            std::make_unique<typename Stage::workspace>();
        std::vector<bin> m_ring;
        std::uint64_t    m_at = 0;
    };

    /// gain | steady{stage}, the stage reached as the library of today reaches it.
    template <typename Stage>
    class chained {
        static auto strip(const typename Stage::design_type& first) {
            return catenae::gain<float, k_ch>(0.5f, 0u) | catenae::steady{Stage(first)};
        }

        using held       = catenae::steady<Stage>;
        using chain_type = decltype(strip(std::declval<const typename Stage::design_type&>()));

      public:
        using stage_type = Stage;

        static constexpr const char* name = "gain | steady{stage}";

        explicit chained(const typename Stage::design_type& first)
        : m_chain(strip(first))
        , m_ring(m_chain.backing_sizes()[0]) {
            m_chain.reset(m_memory->state, catenae::backing<Stage>(m_ring));
        }

        Stage& stage() noexcept {
            return catenae::stage<held>(m_chain).inner();
        }

        template <typename Visit>
        auto states(Visit&& visit) const {
            return visit(held::inner_state(
                chain_type::template stage_state<held>(std::as_const(m_memory->state))));
        }

        void run(std::size_t frames, std::vector<float>& out) {
            static_cast<void>(
                m_chain.process(*m_memory, input_at(m_at, frames), more(out, frames)));
            m_at += frames;
        }

        void taken() noexcept {}

        std::uint64_t frames() const noexcept {
            return m_at;
        }

      private:
        chain_type                                      m_chain;
        std::unique_ptr<catenae::memory_of<chain_type>> m_memory =
            std::make_unique<catenae::memory_of<chain_type>>();
        std::vector<bin> m_ring;
        std::uint64_t    m_at = 0;
    };

    /// What a second state does after its first call.
    enum class second : std::uint8_t {
        runs,          ///< it runs, its calls of other lengths than the first's
        stops_inside,  ///< it is named and runs no more, 24 frames into a hop
        stops_at_edge, ///< it is named and runs no more, a hop just out
        reset_once,    ///< it is named and runs no more, reset
        reset_each,    ///< the same, and reset again after every design set
        left_out,      ///< it is not named; reset at callback 100, it runs and is named again
    };

    /// One stage over two states, their calls of different lengths, or the second parked.
    template <typename Stage, second Second = second::runs>
    class paired {
        static constexpr std::size_t k_resumed = 100; ///< the callback `left_out` runs again at

      public:
        using stage_type = Stage;

        static constexpr const char* name = "two states";

        explicit paired(const typename Stage::design_type& first)
        : m_stage(first) {
            for (one& s : m_states) {
                s.ring.resize(m_stage.backing_size());
                m_stage.reset(*s.state, s.ring);
            }
        }

        Stage& stage() noexcept {
            return m_stage;
        }

        template <typename Visit>
        auto states(Visit&& visit) const {
            if (Second == second::left_out && m_calls <= k_resumed) {
                return visit(std::as_const(*m_states[0].state));
            }
            return visit(std::as_const(*m_states[0].state), std::as_const(*m_states[1].state));
        }

        void run(std::size_t frames, std::vector<float>& out) {
            run_one(m_states[0], frames, out);
            one& other = m_states[1];
            if (Second == second::runs) {
                run_one(other, (frames * 7 + 13) % (2 * Stage::hop), out);
            }
            else if (m_calls == 0) {
                run_one(other, Second == second::stops_at_edge ? Stage::hop : 24, out);
                if (Second != second::stops_inside && Second != second::stops_at_edge) {
                    m_stage.reset(*other.state, other.ring);
                }
            }
            else if (Second == second::left_out && m_calls >= k_resumed) {
                if (m_calls == k_resumed) {
                    m_stage.reset(*other.state, other.ring);
                }
                run_one(other, (frames * 7 + 13) % (2 * Stage::hop), out);
            }
            ++m_calls;
        }

        /// What a caller does where a design was set.
        void taken() noexcept {
            if (Second == second::reset_each && m_calls != 0) {
                m_stage.reset(*m_states[1].state, m_states[1].ring);
            }
        }

        std::uint64_t frames() const noexcept {
            return Second == second::runs ? std::min(m_states[0].at, m_states[1].at)
                                          : m_states[0].at;
        }

      private:
        struct one {
            std::unique_ptr<typename Stage::state> state =
                std::make_unique<typename Stage::state>();
            std::vector<bin> ring;
            std::uint64_t    at = 0;
        };

        void run_one(one& s, std::size_t frames, std::vector<float>& out) {
            const std::size_t made = Stage::outputs_for(*s.state, frames);
            m_stage.run(*s.state, *m_ws, input_at(s.at, frames), more(out, made));
            s.at += frames;
        }

        Stage                                      m_stage;
        std::array<one, 2>                         m_states;
        std::size_t                                m_calls = 0;
        std::unique_ptr<typename Stage::workspace> m_ws =
            std::make_unique<typename Stage::workspace>();
    };


    // The audio side.

    /// What a caller writes around the run.
    enum class form : std::uint8_t {
        once,         ///< take_into(stage, state...), then the run: the form the page shows
        both,         ///< and again after the run
        after,        ///< after the run and not before it
        again,        ///< twice before the run
        yes_to_all,   ///< the caller's own answer after the take: retired, without asking
        asked_before, ///< the question asked before the take, and its answer believed after it
        one_state,    ///< the last state named alone, the one whose calls are the longer
        on_a_copy,    ///< a copy of the stage named, and the stage run
        own_set,      ///< a design taken earlier set by the caller, now and then
        past_slots,   ///< the control side posts a held design past the slots
    };

    /// The pieces of the exchange's one call are private, so a caller retires a design unasked by
    /// handing take_into() an object that answers for the stage: this one gives `answer`.
    template <typename Stage>
    struct answers {
        Stage& stage;
        bool   answer;

        void set_design(const typename Stage::design_type& d) noexcept {
            stage.set_design(d);
        }

        bool settled(const typename Stage::state&) const noexcept {
            return answer;
        }
    };

    struct applied_at {
        std::uint32_t index; ///< the design
        std::uint64_t call;  ///< set before this call
    };

    /// What a run did, for its replay.
    struct run_log {
        std::vector<applied_at>    applied;
        std::vector<std::uint32_t> frames; ///< each call's
        std::vector<float>         out;
    };

    /// The last two designs, kept by an audio thread that sets one again by itself.
    template <typename Design>
    struct taken_by_hand {
        std::optional<Design> before, now;
        std::uint32_t         before_index = 0, now_index = 0;
    };

    template <typename Rig>
    bool settled(Rig& rig) {
        return rig.states(
            [&](const auto&... s) { return (std::as_const(rig.stage()).settled(s) && ...); });
    }

    /// One callback of `frames` frames, `between()` run between the take and the run.
    template <form Form, typename Rig, typename Between>
    void callback(Rig& rig, sketch4::exchange<typename Rig::stage_type::design_type>& designs,
                  taken_by_hand<typename Rig::stage_type::design_type>& kept, std::size_t frames,
                  run_log& log, Between&& between) {
        using stage_type          = typename Rig::stage_type;
        using design_type         = typename stage_type::design_type;
        using store               = table_store<design_type>;
        stage_type&         stage = rig.stage();
        const std::uint64_t call  = log.frames.size();
        const auto          note  = [&](const design_type& d, std::uint64_t before) {
            log.applied.push_back({store::index_of(d), before});
            if (Form == form::own_set) {
                kept.before       = kept.now;
                kept.before_index = kept.now_index;
                kept.now          = d;
                kept.now_index    = log.applied.back().index;
            }
        };
        const auto take = [&](std::uint64_t before) {
            if (rig.states([&](const auto&... s) { return designs.take_into(stage, s...); })) {
                note(stage.design(), before);
                rig.taken();
            }
        };
        if constexpr (Form == form::yes_to_all || Form == form::asked_before) {
            const bool          answer = Form == form::yes_to_all || settled(rig);
            answers<stage_type> said{stage, answer};
            if (rig.states([&](const auto&... s) { return designs.take_into(said, s...); })) {
                note(stage.design(), call);
            }
        }
        else if constexpr (Form == form::one_state) {
            if (rig.states([&](const auto&... s) { // the last of them
                    return designs.take_into(stage, std::get<sizeof...(s) - 1>(std::tie(s...)));
                })) {
                note(stage.design(), call);
            }
        }
        else if constexpr (Form == form::on_a_copy) {
            auto copy = stage;
            if (rig.states([&](const auto&... s) { return designs.take_into(copy, s...); })) {
                note(copy.design(), call); // what the caller believes is heard
            }
        }
        else if constexpr (Form != form::after) {
            take(call);
        }
        if constexpr (Form == form::again) {
            take(call);
        }
        if constexpr (Form == form::own_set) {
            if (call % 13u == 12u && kept.before) {
                stage.set_design(*kept.before);
                std::swap(kept.before, kept.now);
                std::swap(kept.before_index, kept.now_index);
                log.applied.push_back({kept.now_index, call});
            }
        }
        between();
        log.frames.push_back(static_cast<std::uint32_t>(frames));
        rig.run(frames, log.out);
        if constexpr (Form == form::after || Form == form::both) {
            take(call + 1u);
        }
    }


    // The replay.

    struct verdict {
        std::uint64_t values = 0;
        std::uint64_t unlike = 0; ///< those whose bits differ
        std::uint64_t nans   = 0; ///< of the run's, those that are not numbers
    };

    template <typename Rig>
    verdict replay(const run_log& log) {
        using design_type                 = typename Rig::stage_type::design_type;
        using store                       = table_store<design_type>;
        constexpr std::size_t      k_pool = 256;
        constexpr std::uint32_t    k_none = 0xFFFFFFFFu;
        store                      tables(k_pool);
        std::vector<design_type>   made(k_pool, tables.write(0, 0u));
        std::vector<std::uint32_t> index(k_pool, k_none);
        std::vector<std::uint64_t> last(k_pool, 0); // the frames run when it was last set
        std::vector<float>         piece;
        Rig                        rig(made[0]);
        verdict                    v;
        std::size_t                next = 1, now = 0, at = 0, sets = 0;
        index[0] = 0u;
        for (std::uint64_t call = 0; call < log.frames.size(); ++call) {
            for (; sets < log.applied.size() && log.applied[sets].call <= call; ++sets) {
                const std::uint32_t which = log.applied[sets].index;
                last[now]                 = rig.frames();
                if (is_silence(which)) {
                    rig.stage().set_design(store::silence(which));
                    continue;
                }
                const auto  held = std::find(index.begin(), index.end(), which);
                std::size_t slot = static_cast<std::size_t>(held - index.begin());
                if (held == index.end()) { // a table that no hop has read for three
                    slot = next;
                    next = (next + 1u) % k_pool;
                    if (index[slot] != k_none && rig.frames() < last[slot] + 3 * design_type::hop) {
                        std::printf("the replay has too few tables\n");
                        std::exit(2);
                    }
                    made[slot]  = tables.write(slot, which);
                    index[slot] = which;
                }
                rig.stage().set_design(made[slot]);
                now = slot;
            }
            piece.clear();
            rig.run(log.frames[call], piece);
            for (std::size_t n = 0; n < piece.size(); ++n) {
                const float was = log.out[at + n];
                v.unlike += std::memcmp(&piece[n], &was, sizeof was) != 0 ? 1u : 0u;
                v.nans += sketch4::parts::is_finite(was) ? 0u : 1u;
            }
            at += piece.size();
        }
        v.values = at;
        if (at != log.out.size()) {
            std::printf("the replay wrote another count of values\n");
            std::exit(2);
        }
        return v;
    }


    // The two sides together.

    struct result {
        verdict       bits;
        std::uint32_t posted    = 0;     ///< indices posted, the first design's apart
        std::uint64_t taken     = 0;     ///< designs set
        std::uint64_t callbacks = 0;     ///< to the one after which the last had settled
        std::uint64_t refused   = 0;     ///< turns, or a thread's asking, with no slot free
        std::uint64_t waited    = 0;     ///< the most turns in a row with none
        std::uint64_t heard     = 0;     ///< designs a hop was made of
        std::uint64_t inside    = 0;     ///< designs set with a hop gathered in part
        bool          done      = false; ///< every design posted, the last heard
    };

    /// The hop a design set at frame s is first in, by the words of the stage's rule.
    template <typename Stage>
    std::uint64_t hop_of(std::uint64_t s, take_up when) {
        return when == take_up::next_hop ? s / Stage::hop : (s + Stage::hop - 1) / Stage::hop;
    }

    /// `heard` and `inside`, of the first state.
    template <typename Stage>
    void count_heard(const run_log& log, take_up when, result& r) {
        std::uint64_t s = 0, hop = ~std::uint64_t{0};
        std::size_t   sets = 0;
        for (std::uint64_t call = 0; call <= log.frames.size(); ++call) {
            for (; sets < log.applied.size() && log.applied[sets].call == call; ++sets) {
                r.inside += s % Stage::hop != 0u ? 1u : 0u;
                const std::uint64_t k = hop_of<Stage>(s, when);
                r.heard += k != hop ? 1u : 0u;
                hop = k;
            }
            s += call < log.frames.size() ? log.frames[call] : 0u;
        }
    }

    /// One thread, the control side's turn ahead of every callback, a design ready at each.
    /// `between`: a turn between the take and the run as well, where a second thread might be.
    /// `Mixed` false: every design views a slot and none is posted twice.
    template <typename Rig, std::size_t N, form Form = form::once, bool Mixed = true>
    result run_turns(std::uint32_t designs, std::size_t call, take_up when, bool between = false) {
        using design_type = typename Rig::stage_type::design_type;
        sketch4::exchange<design_type> through;
        control_side<design_type, N>   control(through, Form == form::past_slots);
        Rig                            rig(control.first());
        run_log                        log;
        result                         r;
        std::uint64_t                  waiting = 0;
        constexpr std::uint32_t        stride  = Mixed ? 1u : 16u; // is_silence() is of 16
        taken_by_hand<design_type>     kept;
        const auto                     turn = [&] {
            if (r.posted < designs) {
                if (control.post((r.posted + 1u) * stride, r.posted + 1u == designs)) {
                    ++r.posted;
                    waiting = 0;
                }
                else {
                    ++r.refused;
                    ++waiting;
                    r.waited = std::max(r.waited, waiting);
                }
            }
        };
        const std::uint64_t cap  = std::uint64_t{designs} * 32u + 64u;
        std::uint32_t       tail = 0;
        while (log.frames.size() < cap && tail < 8u) {
            turn();
            callback<Form>(rig, through, kept, call, log, [&] {
                if (between) {
                    turn();
                }
            });
            const bool last =
                r.posted == designs
                && table_store<design_type>::index_of(rig.stage().design()) == designs * stride
                && settled(rig);
            if (last && ++tail == 1u) {
                r.callbacks = log.frames.size();
            }
        }
        r.done  = tail == 8u;
        r.taken = log.applied.size();
        count_heard<typename Rig::stage_type>(log, when, r);
        r.bits = replay<Rig>(log);
        return r;
    }

    /// Two threads. The scaffolding's own atomics are relaxed, so they order nothing for the
    /// thread sanitizer: the exchange alone does. The audio thread is held to eight callbacks a
    /// design posted unless the control thread waits for a slot, and its calls are of 0 to 2.5
    /// hops, four in five of them of at most half a hop.
    template <typename Rig, std::size_t N, form Form = form::once>
    result run_threads(std::uint32_t designs, take_up when, std::uint32_t seconds = 120) {
        using design_type          = typename Rig::stage_type::design_type;
        constexpr std::size_t Hop  = Rig::stage_type::hop;
        constexpr std::size_t pace = 8;
        const std::uint64_t   cap  = std::uint64_t{designs} * 200u + 1000u; // a form that is stuck
        static_assert(5 * Hop / 2 <= k_call, "the input is read past its end");
        sketch4::exchange<design_type> through;
        control_side<design_type, N>   control(through, Form == form::past_slots);
        Rig                            rig(control.first());
        run_log                        log;
        result                         r;
        std::atomic<std::uint32_t>     posted{0};
        std::atomic<bool>              waits{false}, stop{false};
        static_cast<void>(input()); // made before either thread

        std::thread audio([&] {
            numbers                    random{0x9E3779B9u};
            std::uint32_t              tail = 0;
            taken_by_hand<design_type> kept;
            const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
            while (tail < 24u && log.frames.size() < cap
                   && std::chrono::steady_clock::now() < until) {
                const std::uint32_t so_far = posted.load(std::memory_order_relaxed);
                if (so_far < designs && !waits.load(std::memory_order_relaxed)
                    && log.frames.size() > pace * (std::uint64_t{so_far} + 1u)) {
                    std::this_thread::yield();
                    continue;
                }
                const std::size_t frames =
                    random.below(5u) == 0u
                        ? random.below(static_cast<std::uint32_t>(5 * Hop / 2 + 1))
                        : random.below(static_cast<std::uint32_t>(Hop / 2 + 1));
                callback<Form>(rig, through, kept, frames, log, [] {});
                const bool last =
                    posted.load(std::memory_order_relaxed) == designs
                    && table_store<design_type>::index_of(rig.stage().design()) == designs
                    && settled(rig);
                tail += last ? 1u : 0u;
                if (waits.load(std::memory_order_relaxed)) {
                    std::this_thread::yield();
                }
            }
            r.done = tail == 24u;
            stop.store(true, std::memory_order_relaxed);
        });
        while (r.posted < designs && !stop.load(std::memory_order_relaxed)) {
            if (control.post(r.posted + 1u, r.posted + 1u == designs)) {
                waits.store(false, std::memory_order_relaxed);
                posted.store(++r.posted, std::memory_order_relaxed);
            }
            else {
                ++r.refused;
                waits.store(true, std::memory_order_relaxed);
                std::this_thread::yield();
            }
        }
        audio.join();
        r.callbacks = log.frames.size();
        r.taken     = log.applied.size();
        count_heard<typename Rig::stage_type>(log, when, r);
        r.bits = replay<Rig>(log);
        return r;
    }

} // namespace together4

#endif // CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_TOGETHER4_TOGETHER4_H
