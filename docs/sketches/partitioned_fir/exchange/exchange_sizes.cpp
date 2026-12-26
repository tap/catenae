// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/exchange): what sketch::exchange costs in bytes for a
// design of 16, 64 and 256 bytes, beside a mailbox of the same bytes and the exchange written for
// the purpose (exchange_reporting.h: one triple buffer of the design and its generation, one
// atomic word for the acknowledgement, and each side's words); and that a static one is
// constant-initialized, so that it is in .bss (nm on the program shows the section; README.md has
// the command).

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <type_traits>

#include "catenae/compiler.h"
#include "exchange_reporting.h"
#include "exchange_sketch.h"

namespace {

    /// A design of `Bytes` bytes that holds a view: a pointer and what else a design carries.
    template <std::size_t Bytes>
    struct design_of {
        const float*  table;
        unsigned char rest[Bytes - sizeof(const float*)];
    };

    /// The same bytes, saying nothing of a view: what a mailbox takes.
    template <std::size_t Bytes>
    struct owned_of {
        unsigned char bytes[Bytes];
    };

    /// A design and its generation, as the exchange's first mailbox carries them.
    template <std::size_t Bytes>
    struct carried_of {
        design_of<Bytes> design;
        std::uint32_t    generation;
    };

} // namespace

namespace catenae {

    template <std::size_t Bytes>
    struct holds_view<design_of<Bytes>> : std::true_type {};

} // namespace catenae

// A static exchange: CATENAE_CONSTINIT makes the build fail if its initialization is dynamic.
CATENAE_CONSTINIT sketch::exchange<design_of<64>> g_static_exchange;
CATENAE_CONSTINIT sketch::exchange_slots<3> g_static_slots;

namespace {

    template <std::size_t Bytes>
    void row() {
        const std::size_t three = 3u * sizeof(design_of<Bytes>);
        std::printf("   %6zu %9zu %10zu %12zu %18zu %12zu\n", sizeof(design_of<Bytes>),
                    sizeof(catenae::mailbox<owned_of<Bytes>>), sizeof(sketch::exchange<design_of<Bytes>>),
                    sizeof(sketch::exchange<design_of<Bytes>>) - three,
                    sizeof(sketch::reporting_exchange<design_of<Bytes>>),
                    sizeof(sketch::reporting_exchange<design_of<Bytes>>) - three);
    }

} // namespace


int main() {
    std::printf("== bytes, a pointer of %zu bytes ==\n", sizeof(void*));
    std::printf("   %6s %9s %10s %12s %18s %12s\n", "design", "mailbox", "exchange", "less 3 of it",
                "reporting_exchange", "less 3 of it");
    row<16>();
    row<64>();
    row<256>();
    std::printf("   exchange_slots<2> %zu, <3> %zu, <4> %zu bytes; reporting_slots<3> %zu, <4> %zu\n",
                sizeof(sketch::exchange_slots<2>), sizeof(sketch::exchange_slots<3>), sizeof(sketch::exchange_slots<4>),
                sizeof(sketch::reporting_slots<3>), sizeof(sketch::reporting_slots<4>));
    const bool trivial = std::is_trivially_destructible<sketch::exchange<design_of<64>>>::value;
    const bool nothing = g_static_exchange.posted() == 0u && g_static_exchange.released() == 0u
                         && g_static_exchange.taken() == 0u && g_static_slots.free_slot(0u) == 1u;
    std::printf("%s  a static exchange is constant-initialized and trivially destructible, and all zero is at rest: "
                "generation 0, nothing posted, slot 0 held\n",
                trivial && nothing ? "PASS" : "FAIL");
    // Unloading: a design that views no slot (a constant), posted, taken and released, frees every
    // slot while the audio side runs on.
    static const float              constant_table[1] = {0.0f};
    sketch::exchange<design_of<64>> through;
    sketch::exchange_slots<2>       slots;
    design_of<64>                   held{};
    const auto                      apply = [&held](const design_of<64>& arrived) noexcept { held = arrived; };
    static float                    table[4];
    design_of<64>                   from_slot{};
    from_slot.table           = table;
    const std::size_t   first = slots.acquire(through); // slot 1: slot 0 holds generation 0
    const std::uint32_t one   = slots.post(through, first, from_slot);
    const bool          took  = through.take(apply);
    through.release();
    const std::size_t second = slots.acquire(through); // slot 0, generation 0's, is free now
    design_of<64>     from_constant{};
    from_constant.table       = constant_table;
    const std::uint32_t two   = through.post(from_constant); // views no slot: nothing is recorded
    const std::size_t   mid   = slots.acquire(through);      // slot 0 still, slot 1 held by the stage
    const bool          again = through.take(apply);
    through.release();
    const std::size_t after = slots.acquire(through);
    const bool        both  = after == 0u && slots.free_slot(through.released()) == 0u;
    slots.posted(0, through.post(from_slot)); // and with slot 0 posted, slot 1 is the free one
    const std::size_t other  = slots.acquire(through);
    const bool        unload = first == 1u && one == 1u && took && second == 0u && two == 2u && mid == 0u && again
                        && held.table == constant_table && both && other == 1u;
    std::printf("%s  a design that views no slot, once taken and released, leaves every slot free\n",
                unload ? "PASS" : "FAIL");
    return (trivial && nothing ? 0 : 1) + (unload ? 0 : 1);
}
