/// @file inject.h
/// @brief `inject<Ch, Generator, Block>`: a generator's signal added to the audio passing through.
///
/// An `inject` adds to each sample of its input the generator's sample for that frame: a pilot
/// tone, a noise floor, a test signal under a programme. A call is taken a block at a time: the
/// generator writes `Block` frames (64 unless given) into the workspace, and they are added to the
/// input, plainly in floating point and saturated at the format's limits in a fixed format. The
/// generator's signal is not a response to the input, so an inject has no latency and no tail.
///
/// | Contract   |                                                                              |
/// |------------|------------------------------------------------------------------------------|
/// | Ports      | the generator's output port, in and out: `port<S, Ch>`, interleaved          |
/// | Ratio      | 1:1, in place, input group 1                                                 |
/// | Configured | the generator, a trivially copyable constant; `generator()` reaches it       |
/// | State      | the generator's; `reset` is the generator's, or zero where it rests at zero  |
/// | Workspace  | `Block` generated frames, 64 unless given: a call is taken a block at a time |
/// | Latency    | exactly 0                                                                    |
/// | Tail       | 0 frames: the generator's signal is not a response to the input              |
/// | Formats    | the generator's; in a fixed format the sum saturates at the format's limits  |
///
/// Its requirements, @reqref{CAT-INJECT-001} to @reqref{CAT-INJECT-003}, are in
/// `requirements/inject.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_INJECT_H
#define CATENAE_INJECT_H

#include "catenae/generator_traits.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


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


/// A generator's signal added to a `Ch`-channel port's audio, `Block` frames at a time.
template <std::size_t Ch, typename Generator, std::size_t Block = 64>
class inject : public one_to_one_immediate {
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

    static constexpr bool is_in_place = true;

    /// An inject over `generator`.
    explicit constexpr inject(const Generator& generator) noexcept
    : m_generator(generator) {}

    /// An inject over a default generator, for one with nothing to configure.
    constexpr inject() noexcept
    : m_generator(Generator{}) {}

    /// The generator.
    constexpr const Generator& generator() const noexcept {
        return m_generator;
    }

    /// The generator, to change between calls.
    constexpr Generator& generator() noexcept {
        return m_generator;
    }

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

  private:
    Generator m_generator;
};


/// `inject{generator}`: the channel count is the generator's port's, the block 64 frames.
template <typename Generator>
inject(const Generator&) -> inject<generator_traits<Generator>::output_port::channels, Generator>;

template <std::size_t Ch, typename Generator, std::size_t Block>
struct is_stage<inject<Ch, Generator, Block>> : std::true_type {};


CATENAE_END_NAMESPACE

#endif // CATENAE_INJECT_H
