// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/third): what two_threads3.cpp and terms3.cpp share, the
// parts of ../together/together.h they need, copied, over the third header's stage: two channels
// convolved to two, hops of 256 frames in callbacks of 64, a state bound for responses of at most
// four partitions a path, and designs that differ in length. Not library code: the makers of
// responses below use the heap, as a host's control thread may.
//
// THIRD_CALLBACK (callbacks3.h) chooses the callback's form, and with it which exchange the rig
// holds: form 1 the exchange as it stands (../exchange/exchange_sketch.h) under take_into.h's
// function, every other form exchange_sketch3.h's copy with the member.

#ifndef CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_THIRD_TOGETHER3_H
#define CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_THIRD_TOGETHER3_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "catenae/chain.h"
#include "catenae/gain.h"
#include "catenae/steady.h"

#include "exchange_sketch3.h"
#include "partitioned_fir_sketch3.h"
#include "take_into.h"

#ifndef THIRD_CALLBACK
#define THIRD_CALLBACK 0
#endif

namespace third {

    constexpr std::size_t k_hop  = 256; ///< the stage's hop
    constexpr std::size_t k_call = 64;  ///< the frames a callback passes
    constexpr std::size_t k_in   = 2;   ///< the input's channels
    constexpr std::size_t k_out  = 2;   ///< the output's channels
    constexpr std::size_t k_most = 4;   ///< the partitions a path a state's ring is bound for

    /// The stage: `Spread` is 0 or the frames a hop's older terms fall over; `Change` what a
    /// design taken up does to its hop.
    template <std::size_t Spread, sketch3::change Change = sketch3::change::fade>
    using convolver = sketch3::partitioned_fir<float, k_in, k_out, k_hop, Spread, Change>;

    using design_type = sketch2::partitioned_fir_design<float, k_in, k_out, k_hop>;
    using spec_type   = design_type::spec_type;
    using bin_type    = design_type::bin_type;
#if THIRD_CALLBACK == 1
    using exchange_type = sketch::exchange<design_type>;
    template <std::size_t Slots>
    using slots_of = sketch::exchange_slots<Slots>;
#else
    using exchange_type = sketch3::exchange<design_type>;
    template <std::size_t Slots>
    using slots_of = sketch3::exchange_slots<Slots>;
#endif

    /// The bins one slot of table storage holds: the longest response, every path `k_most`
    /// partitions.
    constexpr std::size_t k_slot_bins = (k_in * k_out) * k_most * design_type::bins;
    static_assert(k_slot_bins
                      == design_type::table_size_for({k_most * k_hop, k_most * k_hop, k_most * k_hop, k_most * k_hop}),
                  "third: a slot is the packed table of four paths of the most partitions");

    /// A sequence of 32-bit numbers from a seed, the same on every host.
    class numbers {
      public:
        explicit numbers(std::uint32_t seed) noexcept
        : m_state(seed * 2654435761u + 0x9E3779B9u) {
            static_cast<void>(next());
            static_cast<void>(next());
        }

        std::uint32_t next() noexcept {
            m_state ^= m_state << 13;
            m_state ^= m_state >> 17;
            m_state ^= m_state << 5;
            if (m_state == 0u) {
                m_state = 0x9E3779B9u;
            }
            return m_state;
        }

        /// A value in [-1, 1).
        float sample() noexcept {
            return static_cast<float>(static_cast<std::int32_t>(next())) * (1.0f / 2147483648.0f);
        }

      private:
        std::uint32_t m_state;
    };

    /// One response of the matrix: each path's taps.
    struct response {
        std::array<std::vector<float>, k_in * k_out> taps;
    };

    /// A response of these partitions a path, its values a function of `index`: noise whose level
    /// falls by `per_tap` a tap (0.995: 11.1 dB a partition), a path's last partition filled in part.
    inline response response_of(std::uint32_t index, const std::array<std::uint32_t, k_in * k_out>& partitions,
                                float per_tap = 0.995f) {
        response r;
        numbers  from(index ^ 0x5F3759DFu);
        for (std::size_t path = 0; path < k_in * k_out; ++path) {
            const std::uint32_t p = partitions[path];
            if (p == 0u) {
                continue;
            }
            const std::size_t n = (p - 1u) * k_hop + 1u + from.next() % k_hop;
            r.taps[path].resize(n);
            float level = 0.25f;
            for (std::size_t k = 0; k < n; ++k) {
                r.taps[path][k] = from.sample() * level;
                level *= per_tap;
            }
        }
        return r;
    }

    /// Design `index` of a run: 0 the longest, every path `k_most` partitions; any other, each
    /// path from none to `k_most`, by the index.
    inline response response_of(std::uint32_t index) {
        std::array<std::uint32_t, k_in * k_out> partitions{};
        numbers                                 from(index);
        for (std::uint32_t& p : partitions) {
            p = index == 0u ? static_cast<std::uint32_t>(k_most) : from.next() % static_cast<std::uint32_t>(k_most + 1u);
        }
        return response_of(index, partitions);
    }

    /// The transform's scratch: none on the library's own engine.
    inline catenae::span<design_type::scratch_type, design_type::scratch_size> no_scratch() noexcept {
        return catenae::span<design_type::scratch_type, design_type::scratch_size>(nullptr, std::size_t{0});
    }

    /// The design of `r` in `table`, for a state bound for `most` partitions a path. A response
    /// the designer refuses ends the program: the tests make none.
    inline design_type design_into(catenae::span<bin_type> table, const response& r, std::uint32_t most = k_most) {
        spec_type spec = spec_type{}.with_most_partitions(most);
        for (std::size_t i = 0; i < k_in; ++i) {
            for (std::size_t o = 0; o < k_out; ++o) {
                spec = spec.with_response(i, o, r.taps[i * k_out + o]);
            }
        }
        const auto made = design_type::from_spec(spec, table, no_scratch());
        if (!made) {
            std::printf("FAIL  the designer refused a response: status %d\n", static_cast<int>(made.error()));
            std::exit(2);
        }
        return *made;
    }

    /// No response at all, for a state bound for `most` partitions: silence, and no table.
    inline design_type no_response(std::uint32_t most = k_most) {
        return design_into(catenae::span<bin_type>(), response{}, most);
    }

    /// Callback `call`'s input, `k_call` frames of noise, a function of `call`.
    inline void input_of(std::uint64_t call, float* in) noexcept {
        numbers from(static_cast<std::uint32_t>(call) ^ 0xA5A5A5A5u);
        for (std::size_t n = 0; n < k_call * k_in; ++n) {
            in[n] = from.sample() * 0.5f;
        }
    }

    /// How many of `count` values do not have the same bits.
    inline std::size_t differing(const float* a, const float* b, std::size_t count) noexcept {
        std::size_t differ = 0;
        for (std::size_t n = 0; n < count; ++n) {
            differ += std::memcmp(a + n, b + n, sizeof(float)) != 0 ? 1u : 0u;
        }
        return differ;
    }

} // namespace third

#endif // CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_THIRD_TOGETHER3_H
