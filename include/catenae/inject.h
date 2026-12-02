/// @file inject.h
/// @brief `inject<Ch, Generator, Block>`: a generator's signal added to the audio passing
/// through, a block at a time (D55, PLAN.md 6.4).
///
/// | Contract   |                                                                              |
/// |------------|------------------------------------------------------------------------------|
/// | Ports      | the generator's output port, in and out: `port<S, Ch>`, interleaved          |
/// | Ratio      | 1:1, in place, input group 1 (frame-synchronous: no trail, no lead)          |
/// | Output     | each sample of the input plus the generator's for that frame: a pilot tone, |
/// |            | a noise floor, a test signal under a programme                               |
/// | Configured | the generator, a trivially copyable constant; `generator()` reaches it      |
/// | State      | the generator's; `reset` is the generator's, or zero where it rests at zero |
/// | Workspace  | `Block` generated frames (64 unless given): a call is taken a block at a time |
/// | Latency    | exactly 0                                                                    |
/// | Tail       | 0 frames: the generator's signal is not a response to the input             |
/// | Formats    | the generator's; in a fixed format the sum saturates at the format's limits |
/// | Rationale  | D55, D49, D50                                                                |
///
/// @req{CAT-INJECT-001} An inject's output is its input plus what its generator writes over the
/// same frames, sample for sample, in place or not, for any chunking and any `Block`; it is 1:1
/// with no latency and no tail.
/// @req{CAT-INJECT-002} In a fixed format the sum saturates: full scale plus a positive sample
/// is full scale, and the most negative value plus a negative one is the most negative value.
/// @req{CAT-INJECT-003} An inject over a planar port, with a channel count that is not its
/// generator's port's, or over a type that is not a generator, does not compile.
// Copyright 2026 Timothy Place and the catenae contributors
#ifndef CATENAE_INJECT_H
#define CATENAE_INJECT_H

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "catenae/chain.h" // so that a | b composes what this header declares
#include "catenae/detail/abi.h"
#include "catenae/generator_traits.h"
#include "catenae/port.h"
#include "catenae/ratio.h"
#include "catenae/sample_format.h"
#include "catenae/sample_traits.h"
#include "catenae/span.h"
#include "catenae/stage_traits.h"

namespace catenae {
    inline namespace CATENAE_ABI {

        namespace detail {
            /// Whether a port is `port<S, Ch>`, interleaved: what inject adds into.
            template <typename Port>
            struct is_interleaved_audio : std::false_type {};
            template <typename S, std::size_t Ch>
            struct is_interleaved_audio<port<S, Ch, layout::interleaved>> : std::true_type {};

            /// `a + b` in a port's value type: plain in floating point, saturated in a fixed format.
            template <typename V>
            constexpr V inject_sum(V a, V b) noexcept {
                if constexpr (std::is_floating_point<V>::value) {
                    return a + b;
                }
                else {
                    return clamp_sat<V>(std::int64_t{a} + std::int64_t{b});
                }
            }
        } // namespace detail

        /// @brief A generator's signal added to a `Ch`-channel port's audio, `Block` frames at a time.
        template <std::size_t Ch, typename Generator, std::size_t Block = 64>
        class inject {
            using traits = generator_traits<Generator>;
            static_assert(traits::opted_in, "catenae: an inject holds a generator: one that specialises is_generator");
            using port_type = typename traits::output_port;
            static_assert(detail::is_interleaved_audio<port_type>::value,
                          "catenae: an inject adds into interleaved audio, port<S, Ch>");
            static_assert(port_type::channels == Ch, "catenae: an inject's channel count is its generator's port's");
            static_assert(Block >= 1, "catenae: an inject's block is at least one frame");
            using value_type = typename port_type::value_type;

          public:
            using input_port     = port_type;              ///< what the generator's signal is added to
            using output_port    = port_type;              ///< the same
            using generator_type = Generator;              ///< what it holds
            using state          = typename traits::state; ///< the generator's

            /// One block of the generator's frames.
            struct workspace {
                std::array<value_type, Block * Ch> generated; ///< what the generator wrote for this block
            };

            static constexpr ratio       rate_ratio{1, 1};      ///< 1:1
            static constexpr std::size_t input_group = 1;       ///< frame by frame
            static constexpr ratio       max_shortfall{0, 1};   ///< never behind
            static constexpr ratio       max_lead{0, 1};        ///< never ahead
            static constexpr std::size_t output_quantum    = 1; ///< a frame at a time
            static constexpr bool        is_in_place       = true;
            static constexpr bool        has_exact_latency = true;
            static constexpr ratio       exact_latency{0, 1};

            /// An inject over `generator`.
            explicit constexpr inject(const Generator& generator) noexcept
                : m_generator(generator) {}
            /// An inject over a default generator, for one with nothing to configure.
            constexpr inject() noexcept
                : m_generator(Generator{}) {}

            /// The generator.
            constexpr const Generator& generator() const noexcept { return m_generator; }
            /// The generator, to change between calls.
            constexpr Generator& generator() noexcept { return m_generator; }

            /// At rest as the generator is: its own reset, or zero where it rests at zero.
            void reset(state& st) const noexcept {
                if constexpr (traits::rests_at_zero) {
                    st = state{};
                }
                else {
                    m_generator.reset(st);
                }
            }

            /// The input plus the generator's frames, a block at a time.
            std::size_t run(state& st, workspace& ws, span<const value_type> in, span<value_type> out) const noexcept {
                const std::size_t frames = in.size() / Ch;
                for (std::size_t done = 0; done < frames; done += Block) {
                    const std::size_t n = std::min(Block, frames - done);
                    m_generator.generate(st, span<value_type>(ws.generated.data(), n * Ch));
                    for (std::size_t i = 0; i < n * Ch; ++i) {
                        out[done * Ch + i] = detail::inject_sum(in[done * Ch + i], ws.generated[i]);
                    }
                }
                return frames;
            }

            /// n frames in, n out.
            static constexpr std::size_t outputs_for(const state&, std::size_t n) noexcept { return n; }
            /// k frames out need k in.
            static constexpr std::size_t frames_needed(const state&, std::size_t k) noexcept { return k; }
            /// n, from any state.
            static constexpr std::size_t max_outputs_for(std::size_t n) noexcept { return n; }
            /// None.
            stage_latency latency() const noexcept { return {0.0f, 0.0f}; }
            /// None: the generator's signal is not a response to the input.
            std::size_t tail_frames() const noexcept { return 0; }
            /// None.
            std::size_t practical_tail_frames() const noexcept { return 0; }
            /// None.
            float flush_residue() const noexcept { return 0.0f; }

          private:
            Generator m_generator;
        };

        /// `inject{generator}`: the channel count is the generator's port's, the block 64 frames.
        template <typename Generator>
        inject(const Generator&) -> inject<generator_traits<Generator>::output_port::channels, Generator>;

        template <std::size_t Ch, typename Generator, std::size_t Block>
        struct is_stage<inject<Ch, Generator, Block>> : std::true_type {};

    } // namespace CATENAE_ABI
} // namespace catenae

#endif // CATENAE_INJECT_H
