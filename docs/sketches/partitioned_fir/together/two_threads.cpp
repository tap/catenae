// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/together): the revised stage and the exchange between
// two real threads, as a host holds them, and the same run again on one thread.
//
// The control thread, in a loop: asks the bookkeeping for a free slot of table storage, designs a
// response into it (from_spec(), each design's paths from none to four partitions, by the design's
// index), and posts the design through sketch::exchange. The audio thread, a callback of 64 frames
// at a time: runs callbacks.h's function, which takes, applies with set_design(), runs the stage
// and releases once the stage says it has settled; and logs, for each design applied, the index of
// the call it was applied before. Neither side's code waits for the other. The scaffolding holds
// the audio thread to 40 callbacks a design posted, as a stream is held to its clock (so the
// output it keeps for the comparison is bounded), and the control thread yields while no slot is
// free.
//
// When both have stopped, one thread makes the run again with no exchange and no second thread:
// a new stage, the designs that were applied (designed again, into the slots they were in) set
// before the calls they were applied before, over the same input. Every output value must have
// the bits the threads' run wrote.
//
//   two_threads [designs posted a row] [designs posted a row of the schedule]
//
// A row is a rig (the bare stage; gain | steady{stage} in a chain), a placement (not spread; the
// older terms spread over the hop less a callback), a count of slots (2, 3) and where the first
// design's table is (slot 0; no slot, a design of no response). It prints the row's counts and a
// PASS or FAIL line. After the rows comes the schedule: one thread, the control side given its
// turn between every two callbacks with a design ready each time, so that what it waits is the
// rule's and the stage's and not this machine's scheduler's.
//
// TOGETHER_CALLBACK 1 or 2 puts a mistake in the callback (callbacks.h), and TOGETHER_CONTROL 1
// one in the control side: the first design's table in the last slot, and the bookkeeping not
// told. A FAIL line or a sanitizer's report is then the mistake caught. Built under the thread
// sanitizer the same program is the race check: the scaffolding's own atomics are read and
// written relaxed, so that they order nothing for the sanitizer, and the exchange's two mailboxes
// are all that stands between the two threads.

#include <atomic>
#include <memory>
#include <thread>
#include <utility>

#include "callbacks.h"

#ifndef TOGETHER_CONTROL
#define TOGETHER_CONTROL 0
#endif

namespace {

    using namespace together;

    /// gain | steady{stage}: what the chain rig runs.
    template <std::size_t Spread>
    auto make_chain(const design_type& first) noexcept {
        return catenae::chain(catenae::gain<float, k_in>(0.5f, 0u)) | catenae::steady{convolver<Spread>(first)};
    }

    /// The bare stage, its state, its workspace and its ring.
    template <std::size_t Spread>
    class bare_rig {
      public:
        using stage_type = convolver<Spread>;

        static const char* name() noexcept {
            return Spread == 0 ? "the bare stage, not spread" : "the bare stage, spread";
        }

        explicit bare_rig(const design_type& first)
        : m_stage(first)
        , m_state(1)
        , m_workspace(1)
        , m_ring(m_stage.backing_size()) {
            m_stage.reset(m_state[0], m_ring);
        }

        /// The audio thread's callback, as the guide would show it.
        std::size_t callback(exchange_type& designs, catenae::span<const float> in, catenae::span<float> out) noexcept {
            return together::callback(m_stage, m_state[0], m_workspace[0], designs, in, out);
        }

        /// The replay's: a design set, and a call run, with no exchange.
        void apply(const design_type& design) noexcept {
            m_stage.set_design(design);
        }

        std::size_t run(catenae::span<const float> in, catenae::span<float> out) noexcept {
            return m_stage.run(m_state[0], m_workspace[0], in, out);
        }

        bool settled() const noexcept {
            return m_stage.settled(m_state[0]);
        }

      private:
        stage_type                                  m_stage;
        std::vector<typename stage_type::state>     m_state;
        std::vector<typename stage_type::workspace> m_workspace;
        std::vector<bin_type>                       m_ring;
    };

    /// gain | steady{stage}, the chain's memory and the stage's ring.
    template <std::size_t Spread>
    class chain_rig {
      public:
        using stage_type = convolver<Spread>;
        using held_type  = catenae::steady<stage_type>;
        using chain_type = decltype(make_chain<Spread>(std::declval<const design_type&>()));

        static const char* name() noexcept {
            return Spread == 0 ? "gain | steady{stage}, not spread" : "gain | steady{stage}, spread";
        }

        explicit chain_rig(const design_type& first)
        : m_chain(make_chain<Spread>(first))
        , m_memory(1)
        , m_ring(m_chain.backing_sizes()[0]) {
            m_chain.reset(m_memory[0].state, catenae::backing<stage_type>(m_ring));
        }

        std::size_t callback(exchange_type& designs, catenae::span<const float> in, catenae::span<float> out) noexcept {
            return together::callback<stage_type>(m_chain, m_memory[0], designs, in, out);
        }

        void apply(const design_type& design) noexcept {
            catenae::stage<held_type>(m_chain).inner().set_design(design);
        }

        std::size_t run(catenae::span<const float> in, catenae::span<float> out) noexcept {
            return m_chain.process(m_memory[0], in, out);
        }

        bool settled() const noexcept {
            return catenae::stage<held_type>(m_chain).inner().settled(
                held_type::inner_state(chain_type::template stage_state<held_type>(m_memory[0].state)));
        }

      private:
        chain_type                                  m_chain;
        std::vector<catenae::memory_of<chain_type>> m_memory;
        std::vector<bin_type>                       m_ring;
    };

    /// One design posted: its index, and the slot its table is in.
    struct posted_design {
        std::uint32_t index;
        std::uint32_t slot;
    };

    /// One design applied: the generation it was posted as, and the call it was applied before.
    struct applied_design {
        std::uint32_t generation;
        std::uint64_t call;
    };

    /// What a row counts.
    struct row {
        std::uint64_t posted      = 0;     ///< designs posted
        std::uint64_t taken       = 0;     ///< designs taken and applied
        std::uint64_t fades       = 0;     ///< fades run to their end: the stage settled on a design applied
        std::uint64_t overlapped  = 0;     ///< designs applied while the stage had not settled on the last
        std::uint64_t refused     = 0;     ///< times the control side found no slot free
        std::uint64_t most_waited = 0;     ///< the most callbacks begun between such a refusal and a free slot
        std::uint64_t most_fade   = 0;     ///< the most callbacks from a design applied to the stage settled on it
        std::uint64_t calls       = 0;     ///< callbacks run
        std::uint64_t values      = 0;     ///< output values written
        std::uint64_t differ      = 0;     ///< of them, those the replay does not write with the same bits
        bool          finished    = false; ///< the control side posted every design, and the last was heard
        bool          same_count  = false; ///< the replay wrote as many values
    };

    /// The audio side of a row, on whichever thread runs it: one callback at a time, and what it
    /// counts. `settled()` here is the scaffolding's question, for counting alone: the callback
    /// asks its own.
    template <typename Rig>
    class audio_side {
      public:
        audio_side(Rig& rig, exchange_type& through, std::vector<applied_design>& applied) noexcept
        : m_rig(rig)
        , m_through(through)
        , m_applied(applied) {}

        /// Callback `call`: its frames written at `out`. @return the frames written.
        std::size_t callback(std::uint64_t call, float* out) noexcept {
            std::array<float, k_call * k_in> in{};
            const std::uint32_t              before      = m_through.taken();
            const bool                       was_settled = m_rig.settled();
            input_of(call, in.data());
            const std::size_t written = m_rig.callback(m_through, in, catenae::span<float>(out, k_hop * k_out));
            const bool        took    = m_through.taken() != before;
            if (took) {
                m_applied.push_back(applied_design{m_through.taken(), call});
                overlapped += was_settled ? 0u : 1u;
                m_from = was_settled ? call : m_from;
            }
            if ((took || !was_settled) && m_rig.settled()) {
                ++fades;
                const std::uint64_t took_calls = call - m_from + 1u;
                most_fade                      = took_calls > most_fade ? took_calls : most_fade;
            }
            return written;
        }

        bool settled() const noexcept {
            return m_rig.settled();
        }

        std::uint64_t fades      = 0;
        std::uint64_t overlapped = 0;
        std::uint64_t most_fade  = 0;

      private:
        Rig&                         m_rig;
        exchange_type&               m_through;
        std::vector<applied_design>& m_applied;
        std::uint64_t                m_from = 0;
    };

    /// Slot `slot` of a row's table storage.
    catenae::span<bin_type> slot_of(std::vector<bin_type>& storage, std::size_t slot) noexcept {
        return catenae::span<bin_type>(storage.data() + slot * k_slot_bins, k_slot_bins);
    }

    /// One row: the threads' run, then the replay.
    template <typename Rig, std::size_t Slots>
    row run_row(std::uint32_t designs, bool first_in_no_slot) {
        using slots_type = sketch::exchange_slots<Slots>;
        row                   result;
        constexpr std::uint64_t k_pace = 40; // callbacks a design posted
        const std::uint64_t   most_calls = k_pace * (std::uint64_t{designs} + 2u);

        // The control side's storage: Slots tables, each the longest response's.
        std::vector<bin_type> tables(Slots * k_slot_bins);
#if TOGETHER_CONTROL == 1
        constexpr std::size_t first_slot = Slots - 1; // and the bookkeeping, all zero, believes slot 0
#else
        constexpr std::size_t first_slot = 0;
#endif
        const design_type first =
            first_in_no_slot ? no_response() : design_into(slot_of(tables, first_slot), response_of(0));

        Rig                         rig(first);
        exchange_type               through;
        std::vector<posted_design>  posted;
        std::vector<applied_design> applied;
        posted.reserve(designs);
        applied.reserve(designs);
        std::unique_ptr<float[]> out(new float[(most_calls * k_call + k_hop) * k_out]);

        // The scaffolding's own words between the threads, relaxed: they order nothing.
        std::atomic<std::uint64_t> calls{0};        // callbacks begun
        std::atomic<std::uint32_t> posted_count{0}; // designs posted
        std::atomic<std::uint64_t> last{0};         // 2^32 and the last generation posted, once the control side is done
        std::atomic<bool>          give_up{false};

        std::uint64_t refused     = 0;
        std::uint64_t most_waited = 0;
        std::thread   control([&]() {
            slots_type slots;
            if (first_in_no_slot) {
                slots.first_is_elsewhere();
            }
            for (std::uint32_t index = 1; index <= designs; ++index) {
                std::size_t slot = slots.acquire(through);
                if (slot == slots_type::none) {
                    ++refused;
                    const std::uint64_t from = calls.load(std::memory_order_relaxed);
                    while (slot == slots_type::none && !give_up.load(std::memory_order_relaxed)) {
                        std::this_thread::yield();
                        slot = slots.acquire(through);
                    }
                    if (slot == slots_type::none) {
                        break;
                    }
                    const std::uint64_t waited = calls.load(std::memory_order_relaxed) - from;
                    most_waited                = waited > most_waited ? waited : most_waited;
                }
                const design_type design = design_into(slot_of(tables, slot), response_of(index));
                static_cast<void>(slots.post(through, slot, design));
                posted.push_back(posted_design{index, static_cast<std::uint32_t>(slot)});
                posted_count.store(index, std::memory_order_relaxed);
            }
            last.store((std::uint64_t{1} << 32) | through.posted(), std::memory_order_relaxed);
        });

        std::uint64_t    written = 0; // frames
        std::uint64_t    ran     = 0;
        bool             heard   = false;
        audio_side<Rig>  side(rig, through, applied);
        std::thread      audio([&]() {
            std::uint32_t after = 0;
            for (std::uint64_t call = 0; call < most_calls; ++call) {
                // The clock: no more than k_pace callbacks a design posted, while the control side
                // has designs to post. A control side that stops posting ends the row.
                std::uint64_t idle = 0;
                while ((last.load(std::memory_order_relaxed) >> 32) == 0u
                       && call >= k_pace * (std::uint64_t{posted_count.load(std::memory_order_relaxed)} + 1u)
                       && idle < 200000000u) {
                    std::this_thread::yield();
                    ++idle;
                }
                if (idle == 200000000u) {
                    break;
                }
                calls.store(call + 1u, std::memory_order_relaxed);
                written += side.callback(call, out.get() + written * k_out);
                ran                      = call + 1u;
                const std::uint64_t done = last.load(std::memory_order_relaxed);
                if ((done >> 32) != 0u && through.taken() == static_cast<std::uint32_t>(done) && side.settled()) {
                    heard = true;
                    if (++after == 8u) { // the last design's hops, heard
                        break;
                    }
                }
            }
            give_up.store(true, std::memory_order_relaxed);
        });

        control.join();
        audio.join();

        result.posted      = posted.size();
        result.taken       = applied.size();
        result.fades       = side.fades;
        result.overlapped  = side.overlapped;
        result.most_fade   = side.most_fade;
        result.refused     = refused;
        result.most_waited = most_waited;
        result.calls       = ran;
        result.values      = written * k_out;
        result.finished    = heard && posted.size() == designs;

        // The replay: one thread, no exchange, its own storage; the designs applied, in the slots
        // they were in, set before the calls they were applied before.
        std::vector<bin_type> again(Slots * k_slot_bins);
        const design_type     first_again =
            first_in_no_slot ? no_response() : design_into(slot_of(again, first_slot), response_of(0));
        Rig                              replay(first_again);
        std::array<float, k_call * k_in> in{};
        std::vector<float>               piece(k_hop * k_out);
        std::uint64_t                    rewritten = 0;
        std::size_t                      next      = 0;
        for (std::uint64_t call = 0; call < ran; ++call) {
            if (next < applied.size() && applied[next].call == call) {
                const posted_design& which = posted[applied[next].generation - 1u];
                replay.apply(design_into(slot_of(again, which.slot), response_of(which.index)));
                ++next;
            }
            input_of(call, in.data());
            const std::size_t wrote = replay.run(in, piece);
            if (rewritten + wrote <= written) {
                result.differ += differing(piece.data(), out.get() + rewritten * k_out, wrote * k_out);
            }
            rewritten += wrote;
        }
        result.same_count = rewritten == written && next == applied.size();
        return result;
    }

    /// One row of the schedule: one thread, the control side's turn between every two callbacks,
    /// a design ready at each turn. What it waits is then the rule's and the stage's.
    template <typename Rig, std::size_t Slots>
    row run_schedule(std::uint32_t designs) {
        using slots_type = sketch::exchange_slots<Slots>;
        row                         result;
        std::vector<bin_type>       tables(Slots * k_slot_bins);
        Rig                         rig(design_into(slot_of(tables, 0), response_of(0)));
        exchange_type               through;
        slots_type                  slots;
        std::vector<applied_design> applied;
        audio_side<Rig>             side(rig, through, applied);
        std::vector<float>          out(k_hop * k_out);
        std::uint32_t               index   = 1;
        bool                        waiting = false;
        std::uint64_t               from    = 0;
        std::uint64_t               call    = 0;
        std::uint32_t               after   = 0;
        const std::uint64_t         most    = std::uint64_t{designs} * 64u + 64u;
        while (call < most && after < 8u) {
            if (index <= designs) { // the control side's turn
                const std::size_t slot = slots.acquire(through);
                if (slot == slots_type::none) {
                    if (!waiting) {
                        waiting = true;
                        from    = call;
                        ++result.refused;
                    }
                }
                else {
                    if (waiting) {
                        result.most_waited = call - from > result.most_waited ? call - from : result.most_waited;
                        waiting            = false;
                    }
                    static_cast<void>(
                        slots.post(through, slot, design_into(slot_of(tables, slot), response_of(index))));
                    ++index;
                    ++result.posted;
                }
            }
            result.values += side.callback(call, out.data()) * k_out;
            ++call;
            after += index > designs && through.taken() == through.posted() && side.settled() ? 1u : 0u;
        }
        result.taken      = applied.size();
        result.fades      = side.fades;
        result.overlapped = side.overlapped;
        result.most_fade  = side.most_fade;
        result.calls      = call;
        result.finished   = after == 8u;
        return result;
    }

    int g_failed = 0;

    void print_counts(const row& r) {
        std::printf("      posted %llu, taken %llu, never taken %llu; fades run %llu, designs applied before the last "
                    "had settled %llu\n",
                    static_cast<unsigned long long>(r.posted), static_cast<unsigned long long>(r.taken),
                    static_cast<unsigned long long>(r.posted - r.taken), static_cast<unsigned long long>(r.fades),
                    static_cast<unsigned long long>(r.overlapped));
        std::printf("      no slot free %llu times, the most callbacks waited for one %llu; the most callbacks from a "
                    "design applied to the stage settled %llu\n",
                    static_cast<unsigned long long>(r.refused), static_cast<unsigned long long>(r.most_waited),
                    static_cast<unsigned long long>(r.most_fade));
    }

    template <typename Rig, std::size_t Slots>
    void report(std::uint32_t designs, bool first_in_no_slot) {
        const row r = run_row<Rig, Slots>(designs, first_in_no_slot);
        std::printf("%s, %zu slots, the first design in %s\n", Rig::name(), Slots,
                    first_in_no_slot ? "no slot" : "slot 0");
        print_counts(r);
        std::printf("      callbacks %llu, values %llu, differ %llu\n", static_cast<unsigned long long>(r.calls),
                    static_cast<unsigned long long>(r.values), static_cast<unsigned long long>(r.differ));
        const bool counted = r.taken == r.fades + r.overlapped;
        const bool ok      = r.finished && r.same_count && r.differ == 0u && counted;
        std::printf("%s  %s%s%s%s\n", ok ? "PASS" : "FAIL",
                    r.differ == 0u && r.same_count ? "the replay on one thread writes the same bits"
                                                   : "the replay on one thread writes other bits",
                    r.finished ? "" : "; the control side did not post every design, or the last was not heard",
                    r.same_count ? "" : "; the replay wrote another count of values",
                    counted ? "" : "; taken is not fades run and designs applied before the last had settled");
        std::fflush(stdout);
        g_failed += ok ? 0 : 1;
    }

    template <typename Rig, std::size_t Slots>
    void schedule(std::uint32_t designs) {
        const row r = run_schedule<Rig, Slots>(designs);
        std::printf("%s, %zu slots, one thread, the control side's turn before every callback\n", Rig::name(), Slots);
        print_counts(r);
        const bool ok = r.finished && r.posted == designs && r.taken == r.fades + r.overlapped;
        std::printf("%s  every design posted, and the last heard, in %llu callbacks\n", ok ? "PASS" : "FAIL",
                    static_cast<unsigned long long>(r.calls));
        std::fflush(stdout);
        g_failed += ok ? 0 : 1;
    }

} // namespace

int main(int argc, char** argv) {
    const std::uint32_t designs = argc > 1 ? static_cast<std::uint32_t>(std::strtoul(argv[1], nullptr, 10)) : 20000u;
    const std::uint32_t turns   = argc > 2 ? static_cast<std::uint32_t>(std::strtoul(argv[2], nullptr, 10)) : 1000u;
    constexpr std::size_t spread = k_hop - k_call; // the hop less a callback
    std::printf("two threads: Hop %zu in callbacks of %zu frames, %zu in and %zu out, a state bound for %zu partitions "
                "a path;\n%u designs posted a row; a slot of table storage %zu bytes, the design %zu bytes, the "
                "exchange %zu bytes;\ncallback form %d, control form %d, the %s level\n",
                k_hop, k_call, k_in, k_out, k_most, static_cast<unsigned>(designs), k_slot_bins * sizeof(bin_type),
                sizeof(design_type), sizeof(exchange_type), TOGETHER_CALLBACK, TOGETHER_CONTROL,
                CATENAE_CHECKS == CATENAE_CHECKS_AUDIT ? "audit" : "boundary");
    if (designs != 0u) {
        report<bare_rig<0>, 2>(designs, false);
        report<bare_rig<0>, 3>(designs, false);
        report<bare_rig<spread>, 2>(designs, false);
        report<bare_rig<spread>, 3>(designs, false);
        report<chain_rig<0>, 2>(designs, false);
        report<chain_rig<0>, 3>(designs, false);
        report<chain_rig<spread>, 2>(designs, false);
        report<chain_rig<spread>, 3>(designs, false);
        report<bare_rig<spread>, 2>(designs, true);
        report<bare_rig<spread>, 3>(designs, true);
        report<chain_rig<spread>, 2>(designs, true);
        report<chain_rig<spread>, 3>(designs, true);
    }
    if (turns != 0u) {
        std::printf("the schedule: %u designs a row\n", static_cast<unsigned>(turns));
        schedule<bare_rig<0>, 2>(turns);
        schedule<bare_rig<0>, 3>(turns);
        schedule<bare_rig<spread>, 2>(turns);
        schedule<bare_rig<spread>, 3>(turns);
        schedule<chain_rig<spread>, 2>(turns);
        schedule<chain_rig<spread>, 3>(turns);
    }
    std::printf("%d FAIL\n", g_failed);
    return g_failed;
}
