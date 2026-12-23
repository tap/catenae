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

    // Reuse each pending payload at the head, both interior positions and the tail.
    int reuse_payloads() {
        using grin::timing;
        constexpr schedule::entry original[] = {{2, 1, {11, 111}}, {2, 3, {22, 222}}, {4, 1, {33, 333}}};
        // The third insertion ties on both keys and must follow the existing entry.
        constexpr grin::word offsets[] = {0, 2, 2, 7};
        constexpr grin::word sources[] = {1, 2, 3, 0};
        for (std::size_t from = 0; from < 3; ++from) {
            for (std::size_t to = 0; to < 4; ++to) {
                schedule owner{};
                owner.pending.start  = {100, 7};
                owner.pending.frames = 8;
                for (const auto& item : original) {
                    CHECK(owner.commit({100U + item.offset, 7}, item.source, item.payload) == timing::ok);
                }
                const auto& data = owner.pending.entries[from].payload;
                CHECK(owner.commit({99, 7}, 0, data, true) == timing::late);
                CHECK(owner.commit({108, 7}, 0, data, true) == timing::range);
                CHECK(owner.commit({100, 8}, 0, data, true) == timing::stale);
                CHECK(owner.commit({100, 7}, 0, data) == timing::full);
                CHECK(owner.pending.used == 3 && owner.ordinary == 3);
                const schedule::entry inserted{offsets[to], sources[to], original[from].payload};
                CHECK(owner.commit({100U + inserted.offset, 7}, inserted.source, data, true) == timing::ok);
                CHECK(owner.pending.used == 4 && owner.ordinary == 3);
                CHECK(owner.commit({100, 7}, 0, data, true) == timing::full);
                schedule::plan sealed{};
                CHECK(owner.seal(sealed) == timing::ok);
                CHECK(sealed.used == 4);
                for (std::size_t i = 0; i < sealed.used; ++i) {
                    const auto& want = i == to ? inserted : original[i < to ? i : i - 1U];
                    const auto& got  = sealed.entries[i];
                    CHECK(got.offset == want.offset && got.source == want.source);
                    CHECK(got.payload.gain == want.payload.gain && got.payload.pan == want.payload.pan);
                }
            }
        }
        return 0;
    }
} // namespace
int main() {
    using namespace grin;
    CHECK(reuse_payloads() == 0);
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
