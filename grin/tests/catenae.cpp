// Copyright 2026 Timothy Place
#include "catenae/frame_clock.h"
#include "catenae/queue.h"
#include "grin/events.h"

#define CHECK(test)                                                                                                    \
    do {                                                                                                               \
        if (!(test)) {                                                                                                 \
            return 1;                                                                                                  \
        }                                                                                                              \
    } while (false)
int main() {
    using namespace grin;
    constexpr auto clock = catenae::frame_clock::from_spec({1, 1, 64});
    static_assert(clock.has_value());
    catenae::frame_clock_state state{};
    CHECK(clock->begin(state, 500) == 0);
    const arrival received{clock->stamp(state, 503), 1};
    const auto    immediate_event = at(immediate, {}, received, clock->latency_frames());
    CHECK(immediate_event.due.frame == 67);
    using engine  = window<word, 4, 1>;
    using channel = catenae::queue<engine::plan, 2>;
    constexpr channel link{};
    channel::state    queue{};
    engine            prepare{};
    prepare.pending.start   = {64, 1};
    prepare.pending.frames  = 64;
    constexpr time_tag base = time_tag{10} << 32U;
    const mapping      map{base, {0, 1}, 48000, 128};
    const auto         date = at(base + (1U << 23U), map, received, clock->latency_frames());
    CHECK(date.code == timing::ok && date.due.frame == 94);
    CHECK(prepare.commit(date.due, 1, 2) == timing::ok);
    CHECK(prepare.commit(immediate_event.due, 0, 1) == timing::ok);
    engine::plan ready{};
    CHECK(prepare.seal(ready) == timing::ok && link.push(queue, ready));
    ready = {};
    clock->end(state, 64);
    const deadline start{clock->begin(state, 564), 1};
    const auto*    plan = link.front(queue);
    CHECK(plan != nullptr);
    word       trace = 0;
    const auto apply = [&](word offset, word v) noexcept { trace = trace * 10000U + offset * 10U + v; };
    CHECK(engine::visit(*plan, start, 64, apply) == timing::ok);
    link.pop(queue);
    clock->end(state, 64);
    CHECK(trace == 310302U && !link.front(queue));
    return 0;
}
