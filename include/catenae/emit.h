/// @file emit.h
/// @brief `emit<Ch, Generator>`: a generator in a chain, one generated frame for each frame that
/// arrives (D55, PLAN.md 6.4).
///
/// | Contract   |                                                                              |
/// |------------|------------------------------------------------------------------------------|
/// | Ports      | the generator's output port, in and out: interleaved audio or a spectrum,   |
/// |            | with `Ch` channels                                                           |
/// | Ratio      | 1:1, in place, input group 1 (frame-synchronous: no trail, no lead)          |
/// | Input      | counted, never read: the frames that arrive are the generator's clock, and  |
/// |            | their values are discarded. A chain headed by an `emit` and in place is run |
/// |            | over the buffer it fills, `process(memory, buffer, buffer)`                  |
/// | Configured | the generator, a trivially copyable constant; `generator()` reaches it      |
/// | State      | the generator's, reached in a chain by `stage_state<I>(state)`; `reset` is   |
/// |            | the generator's, or zero where the generator rests at zero                  |
/// | Workspace  | none                                                                         |
/// | Latency    | exactly 0                                                                    |
/// | Tail       | 0 frames: its output is not a response to its input, so a flush adds none   |
/// | Formats    | the generator's                                                              |
/// | Rationale  | D55, D49                                                                     |
///
/// @req{CAT-EMIT-001} An emit's output is its generator's, frame for frame, whatever the input
/// holds, in place or not, for any chunking; it is 1:1 with no latency and no tail.
/// @req{CAT-EMIT-002} `emit{generator}` deduces `Ch` from the generator's port; an emit whose
/// channel count is not its generator's port's, or over a type that is not a generator, does
/// not compile.
/// @req{CAT-EMIT-003} An emit's state is its generator's and its reset brings it to the
/// generator's rest: reset again, it writes the same frames again.
// Copyright 2026 Timothy Place and the catenae contributors
#ifndef CATENAE_EMIT_H
#define CATENAE_EMIT_H

#include "catenae/generator_traits.h"
#include "catenae/namespace.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE

/// @brief A generator over a `Ch`-channel port in a chain: the input is its clock.
template <std::size_t Ch, typename Generator>
class emit : public one_to_one_immediate {
    using traits = generator_traits<Generator>;
    static_assert(traits::opted_in, "catenae: an emit holds a generator: one that specialises is_generator");
    using port_type = typename traits::output_port;
    static_assert(port_type::channels == Ch, "catenae: an emit's channel count is its generator's port's");
    static_assert(std::is_same<typename port_type::output_view, span<typename port_type::value_type>>::value,
                  "catenae: an emit writes one span: interleaved audio or a spectrum");
    using value_type = typename port_type::value_type;

  public:
    using input_port     = port_type;              ///< the generator's, counted and not read
    using output_port    = port_type;              ///< the generator's
    using generator_type = Generator;              ///< what it holds
    using state          = typename traits::state; ///< the generator's
    using workspace      = no_workspace;           ///< nothing

    static constexpr bool is_in_place = true;

    /// An emit over `generator`.
    explicit constexpr emit(const Generator& generator) noexcept
        : m_generator(generator) {}
    /// An emit over a default generator, for one with nothing to configure.
    constexpr emit() noexcept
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

    /// As many generated frames as arrived; what arrived is not read.
    std::size_t run(state& st, workspace&, span<const value_type> in, span<value_type> out) const noexcept {
        const std::size_t frames = in.size() / port_type::values_per_frame;
        m_generator.generate(st, out.first(frames * port_type::values_per_frame));
        return frames;
    }

  private:
    Generator m_generator;
};

/// `emit{generator}`: the channel count is the generator's port's.
template <typename Generator>
emit(const Generator&) -> emit<generator_traits<Generator>::output_port::channels, Generator>;

template <std::size_t Ch, typename Generator>
struct is_stage<emit<Ch, Generator>> : std::true_type {};

CATENAE_END_NAMESPACE

#endif // CATENAE_EMIT_H
