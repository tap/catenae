// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/exchange): the instructions one call of each side of
// sketch::exchange executes, counted on a core under QEMU by the ratchet's plugin
// (tools/qemu_insn_plugin/insn_count.c), which reports the most instructions between
// tools/probe/call_marker.h's two markers and their sum. One image an operation, chosen by
// EXCHANGE_COUNT_OP; EXCHANGE_COUNT_BYTES is the design's size. 1,000 bracketed calls, the other
// side's calls made between the brackets. Operation 0 brackets nothing: the markers' own count,
// which exchange_count.py takes from each of the others.
//
//   0  nothing
//   1  post()
//   2  released(), an acknowledgement waiting        3  released(), none
//   4  take(), a design waiting (apply copies it)    5  take(), none
//   6  release(), a generation to say                7  release(), nothing to say
//   8  exchange_slots<3>::acquire()                  9  exchange_slots<3>::post()
//  10  catenae::mailbox::post() of the same bytes   11  catenae::mailbox::take() of them, a value waiting
//  12  reporting_exchange::post()                   13  reporting_exchange::released()
//  14  reporting_exchange::take(), a design waiting 15  reporting_exchange::release(), a generation to say

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <type_traits>

#include "call_marker.h"
#include "exchange_reporting.h"
#include "exchange_sketch.h"

#ifndef EXCHANGE_COUNT_OP
#define EXCHANGE_COUNT_OP 0
#endif
#ifndef EXCHANGE_COUNT_BYTES
#define EXCHANGE_COUNT_BYTES 16
#endif

namespace {

    struct design {
        const float*  table;
        std::uint32_t rest[(EXCHANGE_COUNT_BYTES - sizeof(const float*)) / 4];
    };

    struct owned {
        std::uint32_t words[EXCHANGE_COUNT_BYTES / 4];
    };

} // namespace

namespace catenae {

    template <>
    struct holds_view<design> : std::true_type {};

} // namespace catenae

namespace {

    sketch::exchange<design>           s_through;
    sketch::exchange_slots<3>          s_slots;
    sketch::reporting_exchange<design> s_reporting;
    catenae::mailbox<owned>            s_box;
    float                              s_tables[3][4];
    design                             s_held;  // the audio side's stage
    owned                              s_owned; // the mailbox's taker
    volatile std::uint32_t             s_sink;

} // namespace


int main() {
    static_assert(sizeof(design) == EXCHANGE_COUNT_BYTES, "the design is the size asked for");
    const auto    apply    = [](const design& arrived) noexcept { s_held = arrived; };
    std::uint32_t checksum = 0;
    for (std::uint32_t call = 0; call < 1000u; ++call) {
        design next{};
        next.table   = s_tables[call % 3u];
        next.rest[0] = call;
        owned value{};
        value.words[0] = call;
        static_cast<void>(next); // an operation uses what it needs of these
        static_cast<void>(value);
        static_cast<void>(apply);
        static_cast<void>(s_owned);
#if EXCHANGE_COUNT_OP == 0
        catenae_call_begin();
        catenae_call_end();
#elif EXCHANGE_COUNT_OP == 1
        catenae_call_begin();
        checksum += s_through.post(next);
        catenae_call_end();
        static_cast<void>(s_through.take(apply));
#elif EXCHANGE_COUNT_OP == 2
        static_cast<void>(s_through.post(next));
        static_cast<void>(s_through.take(apply));
        s_through.release();
        catenae_call_begin();
        checksum += s_through.released();
        catenae_call_end();
#elif EXCHANGE_COUNT_OP == 3
        catenae_call_begin();
        checksum += s_through.released();
        catenae_call_end();
#elif EXCHANGE_COUNT_OP == 4
        static_cast<void>(s_through.post(next));
        catenae_call_begin();
        checksum += s_through.take(apply) ? 1u : 0u;
        catenae_call_end();
        checksum += s_held.rest[0];
#elif EXCHANGE_COUNT_OP == 5
        catenae_call_begin();
        checksum += s_through.take(apply) ? 1u : 0u;
        catenae_call_end();
#elif EXCHANGE_COUNT_OP == 6
        static_cast<void>(s_through.post(next));
        static_cast<void>(s_through.take(apply));
        catenae_call_begin();
        s_through.release();
        catenae_call_end();
        checksum += s_through.released();
#elif EXCHANGE_COUNT_OP == 7
        catenae_call_begin();
        s_through.release();
        catenae_call_end();
#elif EXCHANGE_COUNT_OP == 8
        if (call != 0u) {
            static_cast<void>(s_through.take(apply));
            s_through.release();
        }
        catenae_call_begin();
        const std::size_t slot = s_slots.acquire(s_through);
        catenae_call_end();
        next.table = s_tables[slot % 3u];
        checksum += static_cast<std::uint32_t>(slot);
        checksum += slot < 3u ? s_slots.post(s_through, slot, next) : 0u;
#elif EXCHANGE_COUNT_OP == 9
        if (call != 0u) {
            static_cast<void>(s_through.take(apply));
            s_through.release();
        }
        const std::size_t slot = s_slots.acquire(s_through);
        next.table             = s_tables[slot % 3u];
        catenae_call_begin();
        checksum += slot < 3u ? s_slots.post(s_through, slot, next) : 0u;
        catenae_call_end();
#elif EXCHANGE_COUNT_OP == 10
        catenae_call_begin();
        s_box.post(value);
        catenae_call_end();
#elif EXCHANGE_COUNT_OP == 11
        s_box.post(value);
        catenae_call_begin();
        static_cast<void>(s_box.take([](const owned& arrived) noexcept { s_owned = arrived; }));
        catenae_call_end();
        checksum += s_owned.words[0];
#elif EXCHANGE_COUNT_OP == 12
        catenae_call_begin();
        checksum += s_reporting.post(next).generation;
        catenae_call_end();
        static_cast<void>(s_reporting.take(apply));
#elif EXCHANGE_COUNT_OP == 13
        static_cast<void>(s_reporting.post(next));
        static_cast<void>(s_reporting.take(apply));
        s_reporting.release();
        catenae_call_begin();
        checksum += s_reporting.released();
        catenae_call_end();
#elif EXCHANGE_COUNT_OP == 14
        static_cast<void>(s_reporting.post(next));
        catenae_call_begin();
        checksum += s_reporting.take(apply) ? 1u : 0u;
        catenae_call_end();
        checksum += s_held.rest[0];
#elif EXCHANGE_COUNT_OP == 15
        static_cast<void>(s_reporting.post(next));
        static_cast<void>(s_reporting.take(apply));
        catenae_call_begin();
        s_reporting.release();
        catenae_call_end();
        checksum += s_reporting.released();
#endif
        s_sink = checksum;
    }
    std::printf("CATENAE_ICOUNT_DONE ok=1 checksum=%08x\n", static_cast<unsigned>(checksum));
    return 0;
}
