// Copyright 2026 Timothy Place
#include "grin/events.h"
#define CHECK(test)                                                                                                    \
    do {                                                                                                               \
        if (!(test)) {                                                                                                 \
            return 1;                                                                                                  \
        }                                                                                                              \
    } while (false)
namespace {
    struct pair_update {
        grin::word gain;
        grin::word pan;
    };
    using schedule = grin::window<pair_update, 4, 1>;
} // namespace
int main() {
    using namespace grin;
    constexpr time_tag base = time_tag{100} << 32U;
    constexpr mapping  clock{base, {1000, 7}, 48000, 2048};
    constexpr arrival  now{1000, 7};
    static_assert(at(immediate, clock, now, 64).due.frame == 1064);
    static_assert(at(base + (1U << 22U), clock, now, 64).due.frame == 1047);
    static_assert(at(base + 1U, clock, now, 64).due.frame == 1001);
    static_assert(at(base - 1U, clock, now, 64).code == timing::late);
    static_assert(at(base, clock, {1001, 8}, 0).code == timing::stale);
    static_assert(at(base, clock, {2050, 7}, 0).code == timing::stale);
    static_assert(at(base + (time_tag{9} << 32U), clock, now, 0).code == timing::range);
    schedule s{};
    s.pending.start  = {1000, 7};
    s.pending.frames = 8;
    CHECK(s.commit({1008, 7}, 0, {}) == timing::range);
    CHECK(s.commit({1007, 8}, 0, {}) == timing::stale);
    CHECK(s.commit({1007, 7}, 1, {4, 40}) == timing::ok);
    CHECK(s.commit({1002, 7}, 1, {2, 20}) == timing::ok);
    CHECK(s.commit({1002, 7}, 1, {3, 30}) == timing::ok);
    CHECK(s.commit({1002, 7}, 0, {1, 10}) == timing::full);
    CHECK(s.commit({1002, 7}, 0, {1, 10}, true) == timing::ok);
    CHECK(s.commit({1002, 7}, 0, {}, true) == timing::full);
    schedule::plan p{};
    CHECK(s.seal(p) == timing::ok);
    CHECK(s.commit({1002, 7}, 0, {}) == timing::sealed);
    for (word mask = 0; mask < 128U; ++mask) {
        word start    = 0;
        word sequence = 0;
        bool correct  = true;
        for (word end = 1; end <= 8; ++end) {
            if (end == 8 || (mask & (1U << (end - 1U)))) {
                const auto apply = [&](word offset, const pair_update& v) noexcept {
                    ++sequence;
                    if (v.gain != sequence || v.pan != 10U * sequence || start + offset != (sequence == 4U ? 7U : 2U)) {
                        correct = false;
                    }
                };
                CHECK(schedule::visit(p, {1000U + start, 7}, end - start, apply) == timing::ok);
                start = end;
            }
        }
        CHECK(correct && sequence == 4U);
    }
    return 0;
}
