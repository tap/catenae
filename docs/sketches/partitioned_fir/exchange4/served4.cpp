// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/exchange4): catenae::fft_fir, as it stands, through the
// exchange between two real threads. It reads its configuration's design alone and says so nowhere,
// so an adapter of two members says it here. The control thread designs a response into a free
// table and posts it, 10,000 times; the audio thread takes and runs, and keeps what it wrote and
// which design each callback ran. One thread then runs the same callbacks over tables of its own:
// the two are compared by bits. Then the same stage inside a chain, on one thread.
//
//   served4 [DESIGNS]

#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <thread>
#include <vector>

#include "catenae/fft_fir.h"
#include "catenae/gain.h"
#include "exchange4.h"

namespace {

    constexpr std::size_t   k_taps      = 33;
    constexpr std::size_t   k_hop       = 64;
    constexpr std::size_t   k_frames    = 48; // a callback: a hop completes in most, not all
    constexpr std::uint32_t k_responses = 16;
    constexpr std::size_t   k_callbacks = 400000;

    using stage_type  = catenae::fft_fir_any<float, 2, k_taps, k_hop>;
    using design_type = stage_type::design_type;
    using table_type  = design_type::table_type;
    using workspace   = std::array<catenae::complex<double>, design_type::workspace_size>;

    struct posted {
        design_type   design;
        std::uint32_t id;
    };

    /// What an exchange asks of a stage, for one that reads its configuration's design alone.
    template <typename Stage>
    struct reads_its_own {
        Stage&        stage;
        std::uint32_t id;

        void set_design(const posted& p) noexcept {
            stage.set_design(p.design);
            id = p.id;
        }

        template <typename State>
        static constexpr bool settled(const State&) noexcept {
            return true;
        }
    };

    design_type response(std::uint32_t id, table_type& table) {
        static thread_local workspace scratch;
        std::array<float, k_taps>     taps{};
        std::uint32_t                 x = (id + 1u) * 2654435761u;
        for (float& t : taps) {
            x ^= x << 13;
            x ^= x >> 17;
            x ^= x << 5;
            t = static_cast<float>(static_cast<std::int32_t>(x)) * 0x1p-33f;
        }
        const auto made = design_type::from_taps(
            design_type::taps_type::from_table(taps, catenae::stage_latency{0.0f, 0.0f}), table,
            scratch);
        if (!made) {
            std::abort();
        }
        return *made;
    }

} // namespace


template <>
struct catenae::holds_view<posted> : std::true_type {};

namespace {

    bool two_threads(std::uint32_t designs) {
        struct shared {
            sketch4::exchange<posted>  exchange;
            std::array<table_type, 2>  tables;
            table_type                 own; // the first design's, no slot's
            std::atomic<bool>          done{false};
            std::atomic<bool>          waits{false};   // the control thread has no slot
            std::atomic<bool>          stopped{false}; // the audio thread has no room left
            std::atomic<std::uint32_t> so_far{0};
        };
        auto                       s = std::make_unique<shared>();
        sketch4::exchange_slots<2> slots;
        std::vector<float>         in(k_frames * 2 * 97), out(k_callbacks * k_frames * 2);
        std::vector<std::uint32_t> ran, written;
        ran.reserve(k_callbacks);
        written.reserve(k_callbacks);
        std::uint32_t x = 1;
        for (float& v : in) {
            x = x * 1664525u + 1013904223u;
            v = static_cast<float>(static_cast<std::int32_t>(x)) * 0x1p-31f;
        }
        const auto input = [&](std::size_t callback) {
            return catenae::span<const float>(in.data() + callback % 97 * k_frames * 2,
                                              k_frames * 2);
        };
        // The first design views no slot. Before the thread starts: a reset is neither side's.
        slots.reset(s->exchange, slots.elsewhere);
        std::thread   audio([&] {
            stage_type                stage{response(0, s->own)};
            stage_type::state         state{};
            stage_type::workspace     ws;
            reads_its_own<stage_type> served{stage, 0u};
            std::size_t               at = 0;
            while (ran.size() < k_callbacks) {
                const bool last = s->done.load(std::memory_order_acquire);
                // Held to eight callbacks a design posted unless a slot is waited for, by atomics
                // that order nothing. Out of room for what it wrote, it stops and says so.
                if (!last && !s->waits.load(std::memory_order_relaxed)
                    && ran.size() > 8u * (s->so_far.load(std::memory_order_relaxed) + 1u)) {
                    std::this_thread::yield();
                    continue;
                }
                const bool set = s->exchange.take_into(served, state);
                if (last && !set) {
                    return;
                }
                const std::size_t n =
                    stage.run(state, ws, input(ran.size()),
                                catenae::span<float>(out.data() + at, out.size() - at));
                at += n * 2;
                ran.push_back(served.id);
                written.push_back(static_cast<std::uint32_t>(n));
            }
            s->stopped.store(true, std::memory_order_relaxed);
        });
        std::uint32_t taken_up = 0;
        for (std::uint32_t n = 1; n <= designs; ++n) {
            std::size_t slot = slots.writable_slot(s->exchange);
            while (slot == slots.none && !s->stopped.load(std::memory_order_relaxed)) {
                s->waits.store(true, std::memory_order_relaxed);
                std::this_thread::yield();
                slot = slots.writable_slot(s->exchange);
            }
            if (slot == slots.none) {
                break; // the audio thread is gone: the row fails, and ends
            }
            s->waits.store(false, std::memory_order_relaxed);
            const std::uint32_t id = n % k_responses;
            slots.post(s->exchange, slot, posted{response(id, s->tables[slot]), id});
            s->so_far.store(n, std::memory_order_relaxed);
        }
        s->done.store(true, std::memory_order_release);
        audio.join();
        std::array<table_type, k_responses> tables;
        std::vector<design_type>            of;
        for (std::uint32_t id = 0; id < k_responses; ++id) {
            of.push_back(response(id, tables[id]));
        }
        stage_type            stage{of[0]};
        stage_type::state     state{};
        stage_type::workspace ws;
        std::vector<float>    again(4 * k_hop * 2);
        std::size_t           at = 0, differ = 0;
        for (std::size_t c = 0; c < ran.size(); ++c) {
            taken_up += c == 0 || ran[c] != ran[c - 1] ? 1u : 0u;
            stage.set_design(of[ran[c]]);
            const std::size_t n = stage.run(state, ws, input(c), again);
            differ += n != written[c] ? 1u : 0u;
            for (std::size_t i = 0; i < n * 2; ++i) {
                differ += std::memcmp(&again[i], &out[at + i], sizeof(float)) != 0 ? 1u : 0u;
            }
            at += n * 2;
        }
        std::printf("%s  fft_fir between two threads: %u designs, %u of them a callback's, %zu "
                    "callbacks, %zu values, %zu differ\n",
                    differ == 0 && ran.size() < k_callbacks ? "PASS" : "FAIL", designs, taken_up,
                    ran.size(), at, differ);
        return differ == 0 && ran.size() < k_callbacks;
    }

    bool in_a_chain() {
        std::array<table_type, 2>  tables;
        sketch4::exchange<posted>  exchange;
        sketch4::exchange_slots<2> slots;
        auto strip       = catenae::gain<float, 2>{0.5f, 0u} | stage_type{response(1, tables[0])};
        using strip_type = decltype(strip);
        strip_type::state     state;
        strip_type::workspace ws;
        strip.reset(state);
        reads_its_own<stage_type> served{strip.stage<stage_type>(), 1u};
        const design_type         second = response(2, tables[1]);
        slots.post(exchange, slots.writable_slot(exchange), posted{second, 2u});
        const bool set = exchange.take_into(served, strip.stage_state<stage_type>(state));
        std::array<float, 2 * k_hop> in{}, out{};
        in[0]                  = 1.0f;
        const std::size_t n    = strip.process(state, ws, in, out);
        const bool        good = set && n == k_hop && served.id == 2u
                          && slots.writable_slot(exchange) == 0u
                          && strip.stage<stage_type>().design().data() == tables[1].data();
        std::printf("%s  fft_fir in a chain, found by its type\n", good ? "PASS" : "FAIL");
        return good;
    }

} // namespace


int main(int argc, char** argv) {
    const auto designs =
        argc > 1 ? static_cast<std::uint32_t>(std::strtoul(argv[1], nullptr, 10)) : 10000u;
    const bool a = two_threads(designs);
    const bool b = in_a_chain();
    return a && b ? 0 : 1;
}
