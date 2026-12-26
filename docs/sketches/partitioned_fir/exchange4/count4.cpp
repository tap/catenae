// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/exchange4): the instructions one call of the exchange
// executes, on the host by callgrind, which collects in catenae_host_counted(), and on a Cortex-M
// under QEMU by the ratchet's plugin, between tools/probe/call_marker.h's markers. One image an
// operation (COUNT4_OP), a design's size (COUNT4_BYTES) and a count of generations (COUNT4_SERIAL,
// 0 for 64 bits and 1 for 32 that wrap); 1,000 calls, the other side's made outside the brackets.
// Operation 0 brackets nothing: count4.py takes it from the others. count4.py names them.

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <type_traits>

#include "call_marker.h"
#include "catenae/mailbox.h"
#include "exchange4.h"

#ifndef COUNT4_OP
#define COUNT4_OP 0
#endif
#ifndef COUNT4_BYTES
#define COUNT4_BYTES 32
#endif
#ifndef COUNT4_SERIAL
#define COUNT4_SERIAL 0
#endif

namespace {

    using count = std::conditional_t<COUNT4_SERIAL == 0, sketch4::counted, sketch4::serial<32>>;

    struct design {
        const float*  table;
        std::uint32_t rest[(COUNT4_BYTES - sizeof(const float*)) / 4];
    };

    struct owned {
        std::uint32_t words[COUNT4_BYTES / 4];
    };

    /// A stage that steps, and one that fades, by what the exchange calls of them.
    template <bool Fades>
    struct stage {
        design held;

        struct state {
            const float* from;
        };

        void set_design(const design& d) noexcept {
            held = d;
        }

        bool settled(const state& st) const noexcept {
            return !Fades || st.from == held.table;
        }
    };

} // namespace


template <>
struct catenae::holds_view<design> : std::true_type {};

namespace {

    using stage_type = stage<(COUNT4_OP >= 6 && COUNT4_OP <= 9)>;

    sketch4::exchange<design, count>  s_designs;
    sketch4::exchange_slots<2, count> s_slots;
    catenae::mailbox<owned>           s_box;
    float                             s_tables[2][4];
    stage_type                        s_stage;
    stage_type::state                 s_state;
    design                            s_next;
    owned                             s_value;
    owned                             s_got;
    std::size_t                       s_slot;
    std::uint32_t                     s_sum;

    using generation = sketch4::exchange<design, count>::generation;
    [[maybe_unused]] generation s_posted_as;

    void take() noexcept {
        static_cast<void>(s_designs.take_into(s_stage, s_state));
    }

    void settle() noexcept {
        s_state.from = s_stage.held.table;
    }

} // namespace

extern "C" {

CATENAE_PROBE_NOINLINE void catenae_host_counted() noexcept {
    catenae_call_begin();
#if COUNT4_OP == 1
    s_posted_as = s_designs.post(s_next);
#elif COUNT4_OP == 2 || COUNT4_OP == 3
    s_sum += s_designs.retired(s_posted_as) ? 1u : 0u;
#elif COUNT4_OP >= 4 && COUNT4_OP <= 9
    s_sum += s_designs.take_into(s_stage, s_state) ? 1u : 0u;
#elif COUNT4_OP == 10
    s_slot = s_slots.writable_slot(s_designs);
#elif COUNT4_OP == 11
    s_slots.post(s_designs, s_slot, s_next);
#elif COUNT4_OP == 12
    s_box.post(s_value);
#elif COUNT4_OP == 13
    s_sum += s_box.take([](const owned& v) noexcept { s_got = v; }) ? 1u : 0u;
#endif
    catenae_call_end();
}
}


int main() {
    static_assert(sizeof(design) == COUNT4_BYTES, "the design is the size asked for");
    s_slots.post(s_designs, 1, design{s_tables[1], {}}); // both slots posted, slot 0 free
    take();
    settle();
    take();
    for (std::uint32_t call = 0; call < 1000u; ++call) {
        const std::size_t slot = call % 2u;
        s_next                 = design{s_tables[slot], {}};
        s_next.rest[0]         = call;
        s_value.words[0]       = call;
        // Ahead of the call: what it is to find.
#if COUNT4_OP == 2
        s_designs.post(s_next); // set where the stage steps, so a notice waits
        take();
#elif COUNT4_OP == 5 || COUNT4_OP == 7
        s_designs.post(s_next); // a design waits
#elif COUNT4_OP == 8
        s_state.from = nullptr; // a hop in progress still reads another
        s_designs.post(s_next);
        take();
#elif COUNT4_OP == 9
        s_designs.post(s_next);
        take();
        settle(); // the hop is out: a notice to send
#elif COUNT4_OP == 10 || COUNT4_OP == 11
        const std::size_t free = COUNT4_OP == 11 ? s_slots.writable_slot(s_designs) : slot;
        s_slot                 = free;
        s_next.table           = s_tables[free];
        if (COUNT4_OP == 10) {
            s_slots.post(s_designs, free, s_next); // set, so a notice waits and a slot is free
            take();
        }
#elif COUNT4_OP == 13
        s_box.post(s_value);
#endif
        catenae_host_counted();
        // And after it, what puts the two sides back.
#if COUNT4_OP == 1 || COUNT4_OP == 5 || COUNT4_OP == 11
        take();
#elif COUNT4_OP == 7 || COUNT4_OP == 8
        settle();
        take();
#elif COUNT4_OP == 12
        static_cast<void>(s_box.take([](const owned& v) noexcept { s_got = v; }));
#endif
        s_sum += s_stage.held.rest[0] + s_got.words[0] + static_cast<std::uint32_t>(s_slot);
    }
    std::printf("CATENAE_ICOUNT_DONE ok=1 checksum=%08x\n", static_cast<unsigned>(s_sum));
    return 0;
}
