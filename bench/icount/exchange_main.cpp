/// @file exchange_main.cpp
/// @brief The exchange in the ratchet: what a call costs each of its two threads.
//
// Copyright 2026 Timothy Place
//
// CATENAE_EXCHANGE_KIND picks the scenario, each 1000 turns of the same two sides: the control
// thread asks for a table and posts a design of it, and the audio thread makes its one call before a
// run, and but in 3 once more after it. The stage is as small as the exchange allows, a design of 32
// bytes and a state that is one pointer, so a row is the exchange's own cost and not a filter's.
//   0  the whole run, both sides
//   1  the largest take_into() with nothing waiting: what every callback pays
//   2  the largest that sets a design, on a stage that steps, so a table comes back in the call
//   3  the largest on a stage that fades, every other design of the table the state already reads:
//      such a call says that the design before is settled on, sets this one and says so of it too
//   4  the largest writable_slot(), a notice waiting
//   5  the largest post() through the slots
// The checksum folds each design set and each slot given.

#include <array>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <type_traits>

#include "call_marker.h"
#include "catenae/catenae.h"
#include "catenae/compiler.h"

#ifndef CATENAE_EXCHANGE_KIND
#define CATENAE_EXCHANGE_KIND 0
#endif

extern "C" std::uint64_t catenae_host_counted() noexcept;


namespace {

    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;
    constexpr int           k_turns     = 1000;
    constexpr bool          k_fades     = CATENAE_EXCHANGE_KIND == 3;


    /// A design that views a table, 32 bytes on a target of 64-bit pointers.
    struct design {
        const float*                 table;
        std::array<std::uint32_t, 6> numbers;
    };


    /// What an exchange asks of a stage, and nothing else.
    class stage {
      public:
        struct state {
            const float* from; ///< the table the last run read
        };

        constexpr explicit stage(const design& d) noexcept
        : m_design(d) {}

        constexpr const design& design_held() const noexcept {
            return m_design;
        }

        constexpr void set_design(const design& d) noexcept {
            m_design = d;
        }

        constexpr bool settled(const state& st) const noexcept {
            return !k_fades || st.from == m_design.table;
        }

        void run(state& st) const noexcept {
            st.from = m_design.table;
        }

      private:
        design m_design;
    };

} // namespace


template <>
struct catenae::holds_view<design> : std::true_type {};


namespace {

    CATENAE_CONSTINIT std::array<std::array<float, 4>, 2> s_tables{};
    CATENAE_CONSTINIT catenae::exchange<design> s_designs{};
    CATENAE_CONSTINIT catenae::exchange_slots<2> s_slots{};
    CATENAE_CONSTINIT stage                      s_stage{design{s_tables[0].data(), {}}};
    CATENAE_CONSTINIT stage::state s_state{};


    /// Marks a call where this scenario counts its kind.
    template <int Kind, typename Call>
    auto counted(Call&& call) noexcept {
        if constexpr (CATENAE_EXCHANGE_KIND == Kind) {
            catenae_call_begin();
            const auto result = call();
            catenae_call_end();
            return result;
        }
        else {
            return call();
        }
    }


    std::uint64_t fold(std::uint64_t hash, std::uint32_t value) noexcept {
        return (hash ^ value) * k_fnv_prime;
    }


    bool take() noexcept {
        return s_designs.take_into(s_stage, s_state);
    }

} // namespace


// The counted region: callgrind's --toggle-collect names it on the host.
extern "C" CATENAE_PROBE_NOINLINE std::uint64_t catenae_host_counted() noexcept {
    std::uint64_t hash = k_fnv_basis;
    std::size_t   held = 0; // the slot last posted
    s_stage.run(s_state);
    for (int turn = 0; turn < k_turns; ++turn) {
        const bool        again = k_fades && turn % 2 == 1;
        const std::size_t slot  = again ? held : counted<4>([] { return s_slots.writable_slot(s_designs); });
        hash                    = fold(hash, static_cast<std::uint32_t>(slot));
        if (slot != s_slots.none) {
            held = slot;
            const design next{s_tables[slot].data(), {static_cast<std::uint32_t>(turn)}};
            counted<5>([&] {
                s_slots.post(s_designs, slot, next);
                return 0;
            });
        }
        const bool set = counted<(k_fades ? 3 : 2)>(take);
        s_stage.run(s_state);
        const bool after = !k_fades && counted<1>(take);
        hash             = fold(hash, (set ? 2u : 0u) + (after ? 1u : 0u));
        hash             = fold(hash, s_stage.design_held().numbers[0]);
    }
    return hash;
}


int main() {
    const std::uint64_t hash = catenae_host_counted();
    const auto          high = static_cast<std::uint32_t>(hash / 4294967296ull);
    const auto          low  = static_cast<std::uint32_t>(hash % 4294967296ull);
    std::printf("CATENAE_ICOUNT_DONE ok=1 checksum=%08" PRIx32 "%08" PRIx32 "\n", high, low);
    return 0;
}
