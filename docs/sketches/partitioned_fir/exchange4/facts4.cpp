// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/exchange4): what the exchange is on one thread. Its
// bytes beside a mailbox's; a static one constant-initialized, all zero at rest (nm shows its
// section); a design held and posted again, and one of no slot, through the slots; a slot that is
// none, stopped by a check; a reset; and the count that wraps, at 2^32 and at half its range.

#include <csetjmp>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <type_traits>

#include "catenae/compiler.h"
#include "catenae/mailbox.h"
#include "exchange4.h"
#include "fixture4.h"
#include "seam4.h"

namespace {

    using fixture4::design;
    using fixture4::take_up;
    using sketch4::seam;
    using sketch4::serial;

    int           g_fails = 0;
    std::jmp_buf  g_back;
    volatile bool g_expected = false; // whether the next check that fails is the one looked for
    volatile std::uint32_t g_code = 0;
    const std::uint32_t    k_tables[3][1]{};

    CATENAE_CONSTINIT sketch4::exchange<design> g_static_exchange;
    CATENAE_CONSTINIT sketch4::exchange_slots<2> g_static_slots;

    static_assert(std::is_trivially_destructible<sketch4::exchange<design>>::value
                      && std::is_trivially_destructible<sketch4::exchange_slots<2>>::value,
                  "nothing at exit");

    void verdict(bool pass, const char* what) {
        std::printf("%s  %s\n", pass ? "PASS" : "FAIL", what);
        g_fails += pass ? 0 : 1;
    }

    /// A design of `Bytes` bytes, its alignment a pointer's.
    template <std::size_t Bytes>
    struct design_of {
        const float*  table;
        unsigned char rest[Bytes - sizeof(const float*)];
    };

    template <std::size_t Bytes>
    struct owned_of {
        const void* words[Bytes / sizeof(const void*)];
    };

} // namespace


template <std::size_t Bytes>
struct catenae::holds_view<design_of<Bytes>> : std::true_type {};


void catenae::check_failed(check code) noexcept {
    if (!g_expected) {
        std::printf("FAIL  stopped by check %u\n", static_cast<unsigned>(code));
        std::exit(1);
    }
    g_expected = false;
    g_code     = static_cast<std::uint32_t>(code);
    std::longjmp(g_back, 1);
}


namespace {

    template <typename T>
    constexpr unsigned bytes_of() {
        return static_cast<unsigned>(sizeof(T));
    }

    template <std::size_t Bytes>
    void sizes() {
        using exchange32 = sketch4::exchange<design_of<Bytes>, serial<32>>;
        std::printf("  a design of %3u bytes: a mailbox of the same bytes %4u, the exchange %4u, "
                    "with 32-bit generations %4u\n",
                    static_cast<unsigned>(Bytes), bytes_of<catenae::mailbox<owned_of<Bytes>>>(),
                    bytes_of<sketch4::exchange<design_of<Bytes>>>(), bytes_of<exchange32>());
    }

    constexpr design of_slot(std::size_t slot, std::uint32_t stamp) {
        return design{k_tables[slot], 1u, stamp};
    }

} // namespace


int main() {
    sizes<16>();
    sizes<24>();
    sizes<32>();
    sizes<64>();
    std::printf("  exchange_slots<2> %u, <3> %u; with 32-bit generations %u, %u\n",
                bytes_of<sketch4::exchange_slots<2>>(), bytes_of<sketch4::exchange_slots<3>>(),
                bytes_of<sketch4::exchange_slots<2, serial<32>>>(),
                bytes_of<sketch4::exchange_slots<3, serial<32>>>());
    {
        unsigned char zero[sizeof g_static_exchange]{};
        unsigned char none[sizeof g_static_slots]{};
        verdict(std::memcmp(static_cast<const void*>(&g_static_exchange), zero, sizeof zero) == 0
                    && std::memcmp(static_cast<const void*>(&g_static_slots), none, sizeof none)
                           == 0,
                "a static exchange and its slots are all zero at rest");
    }

    using stage_type = fixture4::stage<take_up::steps, 1>;
    using faded_type = fixture4::stage<take_up::fades, 4>;
    {
        // Two rooms loaded, A in slot 0 and B in slot 1, and back to A by the design held.
        auto&             designs = g_static_exchange;
        auto&             slots   = g_static_slots;
        const design      a = of_slot(0, 1u), b = of_slot(1, 2u);
        stage_type        stage{a};
        stage_type::state state;
        stage.reset(state);
        bool good = slots.writable_slot(designs) == 1u;
        slots.post(designs, 1, b);
        good = good && slots.writable_slot(designs) == slots.none;
        good = good && designs.take_into(stage, state) && slots.writable_slot(designs) == 0u;
        slots.post(designs, 0, a); // held, posted again: its table was not written
        good = good && slots.writable_slot(designs) == slots.none;
        good = good && designs.take_into(stage, state) && slots.writable_slot(designs) == 1u;
        verdict(good && same_view(stage.design_of(), a),
                "a design held and posted again through the slots keeps its table");
        // Unload: a design of no slot, and then every table is free.
        slots.post(designs, slots.elsewhere, design{nullptr, 0u, 3u});
        good = designs.take_into(stage, state) && slots.writable_slot(designs) == 0u;
        slots.post(designs, 0, a);
        good = good && slots.writable_slot(designs) == 1u;
        verdict(good, "a design of no slot through the slots leaves every table free");
    }
    {
        sketch4::exchange<design>  designs;
        sketch4::exchange_slots<2> slots;
        volatile bool              stopped = false;
        if (setjmp(g_back) == 0) {
            g_expected = true;
            slots.post(designs, slots.none, of_slot(0, 1u));
        }
        else {
            stopped = g_code == static_cast<std::uint32_t>(catenae::check::argument_out_of_range);
        }
        verdict(stopped, "a post to the slot writable_slot() gives with none free stops, code 14");
    }
    {
        // A fade's notice: the old table is held until the hop is out, and a second design waits.
        sketch4::exchange<design>  designs;
        sketch4::exchange_slots<3> slots;
        faded_type                 stage{of_slot(0, 1u)};
        faded_type::state          state;
        stage.reset(state);
        fixture4::heard h{};
        const auto      none = [](const design&) { return std::uint64_t{0}; };
        slots.post(designs, 1, of_slot(1, 2u));
        designs.take_into(stage, state);
        stage.run(state, 3u, h, none);
        slots.post(designs, 2, of_slot(2, 3u));
        bool good = slots.writable_slot(designs) == slots.none;
        stage.run(state, 1u, h, none);                  // the hop is out, faded to slot 1's
        good = good && designs.take_into(stage, state); // notice of slot 1's, then slot 2's set
        good = good && slots.writable_slot(designs) == 0u;
        verdict(good, "with a third design waiting, the settled one is told of before it is taken");
        stage.reset(state);
        slots.reset(designs, 2);
        good = slots.writable_slot(designs) == 0u;
        slots.post(designs, 0, of_slot(0, 4u));
        good = good && slots.writable_slot(designs) == 1u && designs.take_into(stage, state);
        verdict(good, "a reset names the table the stage holds, and the others are free");
    }
    {
        // A slot given and not yet posted, while a lower one comes free.
        sketch4::exchange<design>  designs;
        sketch4::exchange_slots<3> slots;
        faded_type                 stage{of_slot(0, 1u)};
        faded_type::state          state;
        stage.reset(state);
        fixture4::heard h{};
        const auto      none = [](const design&) { return std::uint64_t{0}; };
        slots.post(designs, 1, of_slot(1, 2u));
        designs.take_into(stage, state);
        bool good = slots.writable_slot(designs) == 2u; // slot 0 is faded from: slot 2 is given
        stage.run(state, 4u, h, none);
        designs.take_into(stage, state);
        good = good && slots.writable_slot(designs) == 0u; // asked again, another
        slots.post(designs, 0, of_slot(0, 3u));
        good = good && slots.writable_slot(designs) == 2u; // the one given is writable still
        verdict(good, "a slot given stays writable until it is posted, though asked again a lower "
                      "one may be given");
    }
    {
        // The count that wraps. 200 designs across 2^32 pass; 2^31 posts on, the slots are wrong.
        sketch4::exchange<design, serial<32>>  designs;
        sketch4::exchange_slots<2, serial<32>> slots;
        stage_type                             stage{of_slot(0, 0u)};
        stage_type::state                      state;
        stage.reset(state);
        seam::start_at(designs, 0xFFFFFFFFu - 100u);
        seam::hold_at(slots, 0, 0xFFFFFFFFu - 100u);
        bool good = true;
        for (std::uint32_t n = 1; n <= 200u; ++n) {
            const std::size_t slot = slots.writable_slot(designs);
            good                   = good && slot == n % 2u;
            slots.post(designs, slot, of_slot(slot, n));
            good = good && designs.take_into(stage, state) && stage.design_of().stamp == n;
        }
        verdict(good, "32-bit generations: 200 designs across 2^32, a table each");
        seam::start_at(designs, 0x7FFFFFFFu); // as 2^31 - 1 designs of no slot, taken, leave it
        seam::hold_at(slots, 0, 0u);
        seam::hold_at(slots, 1, 1u);
        slots.post(designs, slots.elsewhere, design{nullptr, 0u, 0u});
        designs.take_into(stage, state);
        slots.post(designs, slots.elsewhere, design{nullptr, 0u, 0u});
        designs.take_into(stage, state);
        verdict(
            slots.writable_slot(designs) == slots.none,
            "32-bit generations: after 2^31 designs of no slot, two free tables are never free");
    }
    {
        // 64-bit generations, from 2^32 - 101 and from as far on as a year of posts at 10^9 a
        // second.
        bool good = true;
        for (const std::uint64_t from :
             {std::uint64_t{0xFFFFFFFFu} - 100u, std::uint64_t{31536000000000000u}}) {
            sketch4::exchange<design>  designs;
            sketch4::exchange_slots<2> slots;
            stage_type                 stage{of_slot(0, 0u)};
            stage_type::state          state;
            stage.reset(state);
            seam::start_at(designs, from);
            for (std::uint32_t n = 1; n <= 200u; ++n) {
                slots.post(designs, n % 2u, of_slot(n % 2u, n));
                good = good && designs.take_into(stage, state)
                       && slots.writable_slot(designs) == (n + 1u) % 2u;
            }
        }
        verdict(good, "64-bit generations: no post is near a wrap, and 2^32 is not one");
    }
    std::printf("%d FAIL\n", g_fails);
    return g_fails;
}
