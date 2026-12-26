// Copyright 2026 Timothy Place
//
// An independent checker's program over the real exchange_sketch.h, on one thread:
//   1  the edge cases, call by call: release() before any take and twice, a take with nothing,
//      the first post before any take, a post never taken, reset;
//   2  random sequences of calls against a reference written apart from the header, whose
//      generations are 64-bit and never wrap, from first generations at 0, just below 2^31 and
//      just below 2^32, with a stand-in stage that steps or fades: every answer compared, and a
//      slot handed out must be viewed by nothing the audio side can still read;
//   3  (argument "window") 2^31 posts of a design that views no slot, the audio side not running,
//      then one design in a slot: whether the helper then calls that slot free.

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>

#include "exchange_sketch.h"

namespace {

    struct design {
        const std::uint32_t* table; // the view: null, a design that views no slot
        std::uint32_t        id;
    };

} // namespace

namespace catenae {

    template <>
    struct holds_view<design> : std::true_type {};

} // namespace catenae

namespace {

    int g_fail = 0;

    void expect(bool ok, const char* what) {
        std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
        if (!ok) {
            ++g_fail;
        }
    }

    std::array<std::array<std::uint32_t, 4>, 4> g_tables{};

    template <std::size_t N>
    bool edge_cases() {
        bool ok = true;
        sketch::exchange<design>  x;
        sketch::exchange_slots<N> slots;
        int applied = 0;
        auto apply  = [&](const design&) noexcept { ++applied; };
        // At rest.
        ok = ok && x.posted() == 0u && x.released() == 0u && x.taken() == 0u && !x.retired(0u);
        // A take with nothing; release() before any take, and twice.
        ok = ok && !x.take(apply) && applied == 0;
        x.release();
        x.release();
        ok = ok && x.released() == 0u && !x.retired(0u) && x.taken() == 0u;
        // The first post before any take; the helper holds slot 0 for generation 0.
        std::size_t s = slots.acquire(x);
        ok            = ok && s == 1u;
        ok            = ok && slots.post(x, s, design{g_tables[s].data(), 1u}) == 1u && x.posted() == 1u;
        // release() with a design posted and not taken says nothing.
        x.release();
        ok = ok && x.released() == 0u && !x.retired(0u) && !x.retired(1u);
        if (N == 2) {
            ok = ok && slots.acquire(x) == slots.none;
        }
        else {
            // A post never taken: a second design replaces the first.
            s  = slots.acquire(x);
            ok = ok && s == 2u;
            ok = ok && slots.post(x, s, design{g_tables[s].data(), 2u}) == 2u;
            ok = ok && slots.acquire(x) == (N == 3 ? slots.none : std::size_t{3});
        }
        const std::uint32_t newest = x.posted();
        // The take gives the newest, once; taken() is its generation inside apply.
        std::uint32_t inside = 0xDEADu;
        std::uint32_t got    = 0;
        ok = ok && x.take([&](const design& d) noexcept {
            inside = x.taken();
            got    = d.id;
        });
        ok = ok && inside == newest && got == newest && x.taken() == newest;
        ok = ok && !x.take(apply) && applied == 0;
        // Not released yet: nothing is free that was not.
        ok = ok && x.released() == 0u && !x.retired(0u);
        // release(), twice: the generation is said once and stays said.
        x.release();
        ok = ok && x.released() == newest && x.retired(0u) && !x.retired(newest);
        if (N >= 3) {
            ok = ok && x.retired(1u); // the design never taken: its storage is free with the first's
        }
        x.release();
        ok = ok && x.released() == newest && !x.retired(newest);
        // The helper frees slot 0, and the slot of the design never taken, and not the newest's.
        s  = slots.acquire(x);
        ok = ok && s == 0u;
        // reset(): at rest again, the helper told which slot the stage's design views.
        const std::size_t held = N == 2 ? 1u : 2u; // the slot the stage's design views
        x.reset();
        slots.first_is(held);
        ok = ok && x.posted() == 0u && x.released() == 0u && x.taken() == 0u && !x.take(apply);
        s  = slots.acquire(x);
        ok = ok && s == 0u; // any slot but the held one
        ok = ok && slots.post(x, s, design{g_tables[s].data(), 7u}) == 1u;
        ok = ok && x.take(apply) && applied == 1;
        x.release();
        s  = slots.acquire(x);
        ok = ok && s == (held == 1u ? 1u : 1u); // the lowest free: 1 (free all along, or freed now)
        return ok;
    }

    // The reference: what the header's words say, in 64-bit generations.
    template <std::size_t N>
    struct reference {
        std::uint64_t posted = 0, released_seen = 0, taken = 0, acknowledged = 0;
        bool          forward_fresh = false;
        std::uint64_t forward_gen   = 0;
        int           forward_slot  = -1;
        bool          back_fresh    = false;
        std::uint64_t back_gen      = 0;
        std::array<bool, N>          busy{};
        std::array<std::uint64_t, N> gen{};
    };

    template <std::size_t N>
    bool random_calls(std::uint32_t first, bool fades, std::uint64_t seed, std::size_t calls, std::size_t& compared,
                      std::size_t& handed) {
        std::mt19937_64 rng(seed);
        sketch::exchange<design>  x;
        sketch::exchange_slots<N> slots;
        reference<N>              ref;
        const std::uint64_t base = (std::uint64_t{1} << 40) + first; // the reference's generation 0
        const int first_slot     = static_cast<int>(rng() % (N + 1)); // N: the first design views no slot
        x.reset_at(first);
        if (first_slot == static_cast<int>(N)) {
            slots.first_is_elsewhere();
        }
        else {
            slots.first_is(static_cast<std::size_t>(first_slot), first);
            ref.busy[static_cast<std::size_t>(first_slot)] = true;
            ref.gen[static_cast<std::size_t>(first_slot)]  = base;
        }
        ref.posted = ref.released_seen = ref.taken = ref.acknowledged = base;
        // The stand-in stage: the slot its design views, and the one it fades from (-2: none).
        int  cur = first_slot == static_cast<int>(N) ? -1 : first_slot;
        int  old = -2;
        bool ok  = true;
        int  have = -1; // a slot acquired and not yet posted
        for (std::size_t n = 0; n < calls && ok; ++n) {
            switch (rng() % 8) {
                case 0:
                case 1: { // acquire
                    if (have >= 0) {
                        break;
                    }
                    const std::size_t s = slots.acquire(x);
                    // the reference
                    if (ref.back_fresh) {
                        ref.released_seen = ref.back_gen;
                        ref.back_fresh    = false;
                    }
                    std::size_t want = N;
                    for (std::size_t i = 0; i < N; ++i) {
                        if (ref.busy[i] && ref.released_seen > ref.gen[i]) {
                            ref.busy[i] = false;
                        }
                    }
                    for (std::size_t i = 0; i < N; ++i) {
                        if (!ref.busy[i]) {
                            want = i;
                            break;
                        }
                    }
                    ok = ok && s == want;
                    ++compared;
                    if (s != slots.none) {
                        // Nothing the audio side can still read views it.
                        const int is = static_cast<int>(s);
                        ok           = ok && is != cur && is != old && !(ref.forward_fresh && ref.forward_slot == is);
                        ++handed;
                        have = is;
                    }
                    break;
                }
                case 2:
                case 3: { // post what was acquired; now and then a design that views no slot
                    const bool nowhere = rng() % 16 == 0;
                    if (have < 0 && !nowhere) {
                        break;
                    }
                    std::uint32_t g = 0;
                    if (nowhere) {
                        g = x.post(design{nullptr, 0u});
                    }
                    else {
                        g = slots.post(x, static_cast<std::size_t>(have), design{g_tables[static_cast<std::size_t>(have)].data(), 0u});
                        ref.busy[static_cast<std::size_t>(have)] = true;
                        ref.gen[static_cast<std::size_t>(have)]  = ref.posted + 1;
                    }
                    ++ref.posted;
                    ref.forward_fresh = true;
                    ref.forward_gen   = ref.posted;
                    ref.forward_slot  = nowhere ? -1 : have;
                    ok                = ok && g == static_cast<std::uint32_t>(ref.posted) && x.posted() == g;
                    ++compared;
                    if (!nowhere) {
                        have = -1;
                    }
                    break;
                }
                case 4:
                case 5: { // take
                    const design* seen   = nullptr;
                    design        copy{};
                    std::uint32_t inside = 0;
                    const bool    took   = x.take([&](const design& d) noexcept {
                        copy   = d;
                        seen   = &copy;
                        inside = x.taken();
                    });
                    ok = ok && took == ref.forward_fresh;
                    ++compared;
                    if (took) {
                        ref.forward_fresh = false;
                        ref.taken         = ref.forward_gen;
                        ok = ok && inside == static_cast<std::uint32_t>(ref.taken) && x.taken() == inside;
                        const int slot = ref.forward_slot;
                        ok = ok && (slot < 0 ? seen->table == nullptr : seen->table == g_tables[static_cast<std::size_t>(slot)].data());
                        if (fades && old == -2) {
                            old = cur;
                        }
                        cur = slot;
                    }
                    break;
                }
                case 6: { // the stage settles (a faded hop is out), or is reset
                    old = -2;
                    break;
                }
                default: { // release, where the stage has settled; the control side asks retired() of what it holds
                    if (old == -2) {
                        x.release();
                        if (ref.taken != ref.acknowledged) {
                            ref.back_fresh    = true;
                            ref.back_gen      = ref.taken;
                            ref.acknowledged  = ref.taken;
                        }
                    }
                    const std::uint32_t r = x.released();
                    if (ref.back_fresh) {
                        ref.released_seen = ref.back_gen;
                        ref.back_fresh    = false;
                    }
                    ok = ok && r == static_cast<std::uint32_t>(ref.released_seen);
                    ++compared;
                    for (std::size_t i = 0; i < N; ++i) {
                        if (ref.busy[i]) {
                            ok = ok && x.retired(static_cast<std::uint32_t>(ref.gen[i])) == (ref.released_seen > ref.gen[i]);
                            ok = ok && slots.generation_of(i) == static_cast<std::uint32_t>(ref.gen[i]);
                            ++compared;
                        }
                    }
                    break;
                }
            }
        }
        return ok;
    }

    int window() {
        // 2 slots; the first design in slot 0. The audio side does not run.
        sketch::exchange<design>  x;
        sketch::exchange_slots<2> slots;
        const std::uint64_t many = std::uint64_t{1} << 31;
        for (std::uint64_t n = 0; n < many; ++n) {
            static_cast<void>(x.post(design{nullptr, 0u})); // a design that views no slot: recorded nowhere
        }
        std::printf("  %llu designs that view no slot posted, none taken: posted() %u, released() %u\n",
                    static_cast<unsigned long long>(many), x.posted(), x.released());
        const std::size_t s = slots.acquire(x);
        std::printf("  acquire() gives slot %zu\n", s);
        const std::uint32_t g = slots.post(x, s, design{g_tables[s].data(), 1u});
        std::printf("  a design that views slot %zu posted as generation %u; it is not taken\n", s, g);
        const std::size_t again = slots.acquire(x);
        std::printf("  acquire() again gives slot %zu (none is %zu); retired(%u) is %d\n", again, slots.none, g,
                    x.retired(g) ? 1 : 0);
        const design* seen = nullptr;
        design        copy{};
        x.take([&](const design& d) noexcept {
            copy = d;
            seen = &copy;
        });
        const bool views = seen != nullptr && seen->table == g_tables[again < 2 ? again : 0].data() && again < 2;
        std::printf("  the audio side now takes generation %u, whose design views slot %d\n", x.taken(),
                    seen == nullptr || seen->table == nullptr ? -1 : (seen->table == g_tables[0].data() ? 0 : 1));
        std::printf("%s  3: after 2^31 posts recorded nowhere the helper hands out the slot of a design posted and not yet taken\n",
                    views ? "FINDING" : "not so");
        return 0;
    }

} // namespace

int main(int argc, char** argv) {
    if (argc > 1 && std::strcmp(argv[1], "window") == 0) {
        return window();
    }
    expect(edge_cases<2>(), "1: the edge cases, 2 slots");
    expect(edge_cases<3>(), "1: the edge cases, 3 slots");
    expect(edge_cases<4>(), "1: the edge cases, 4 slots");
    const std::size_t   runs    = argc > 1 ? static_cast<std::size_t>(std::atol(argv[1])) : 2000;
    const std::uint32_t firsts[] = {0u, 1u, 0x7FFFFFF0u, 0x7FFFFFFFu, 0x80000000u, 0xFFFFFF00u, 0xFFFFFFF0u, 0xFFFFFFFFu};
    for (const std::uint32_t first : firsts) {
        for (const bool fades : {false, true}) {
            std::size_t compared = 0;
            std::size_t handed   = 0;
            bool        ok       = true;
            for (std::size_t run = 0; run < runs; ++run) {
                const std::uint64_t seed = (std::uint64_t{first} << 20) ^ (run * 2654435761u) ^ (fades ? 0x55u : 0u);
                ok = ok && random_calls<2>(first, fades, seed, 3000, compared, handed);
                ok = ok && random_calls<3>(first, fades, seed + 1, 3000, compared, handed);
                ok = ok && random_calls<4>(first, fades, seed + 2, 3000, compared, handed);
            }
            char line[200];
            std::snprintf(line, sizeof line,
                          "2: from generation %10u, stage %s: %zu runs of 3000 calls with 2, 3 and 4 slots, %zu answers compared, "
                          "%zu slots handed out",
                          first, fades ? "fades" : "steps", runs, compared, handed);
            expect(ok, line);
        }
    }
    std::printf("%d FAIL\n", g_fail);
    return g_fail;
}
