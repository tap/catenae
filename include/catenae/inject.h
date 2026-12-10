/// @file inject.h
/// @brief `inject<Ch, Generator, Block>`: a generator's signal added to the audio passing through.
///
/// An `inject` adds to each sample of its input the generator's sample for that frame: a pilot
/// tone, a noise floor, a test signal under a programme. A call is taken a block at a time: the
/// generator writes `Block` frames (64 unless given) into the workspace, and they are added to the
/// input, plainly in floating point and saturated at the format's limits in a fixed format. The
/// generator's signal is not a response to the input, so an inject has no latency and no tail. A
/// generator's controls are the inject's own: its `run` takes each control's view after `out` and
/// gives each block its part of every one, and its `run_held`, which a flush runs, calls
/// `generate_held`. An inject of a generator with no control has neither, and no `controls`.
///
/// | Contract   |                                                                              |
/// |------------|------------------------------------------------------------------------------|
/// | Ports      | the generator's output port, in and out: `port<S, Ch>`, interleaved          |
/// | Controls   | the generator's, as its own, each block given its part of each               |
/// | Ratio      | 1:1, in place, input group 1                                                 |
/// | Configured | the generator, a trivially copyable constant; `generator()` reaches it       |
/// | State      | the generator's; `reset` is the generator's, or zero where it rests at zero  |
/// | Workspace  | `Block` generated frames, 64 unless given: a call is taken a block at a time |
/// | Latency    | exactly 0                                                                    |
/// | Tail       | 0 frames: the generator's signal is not a response to the input              |
/// | Formats    | the generator's; in a fixed format the sum saturates at the format's limits  |
///
/// Its requirements, @reqref{CAT-INJECT-001} to @reqref{CAT-INJECT-004}, are in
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

    /// What every inject has, whatever its generator's controls: all but its run.
    template <std::size_t Ch, typename Generator, std::size_t Block>
    class inject_core : public one_to_one_immediate {
      protected:
        using traits = generator_traits<Generator>;
        static_assert(traits::opted_in, "catenae: an inject holds a generator: one that specialises is_generator");
        using port_type = typename traits::output_port;
        static_assert(is_interleaved_audio<port_type>::value,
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
        explicit constexpr inject_core(const Generator& generator) noexcept
        : m_generator(generator) {}

        /// An inject over a default generator, for one with nothing to configure.
        constexpr inject_core() noexcept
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

      private:
        Generator m_generator;
    };

    /// An inject's run, chosen by its generator's list of controls.
    template <std::size_t Ch, typename Generator, std::size_t Block, typename List>
    class inject_forms;

    /// No control: one run, of four arguments, and no `controls` member.
    template <std::size_t Ch, typename Generator, std::size_t Block>
    class inject_forms<Ch, Generator, Block, control_list<>> : public inject_core<Ch, Generator, Block> {
        using core       = inject_core<Ch, Generator, Block>;
        using value_type = typename core::value_type;

      public:
        using core::core;
        constexpr inject_forms() noexcept = default;
        using typename core::state;
        using typename core::workspace;

        /// The input plus the generator's frames, a block at a time.
        std::size_t run(state& st, workspace& ws, span<const value_type> in, span<value_type> out) const noexcept {
            const std::size_t frames = in.size() / Ch;
            for (std::size_t done = 0; done < frames; done += Block) {
                const std::size_t n = std::min(Block, frames - done);
                this->generator().generate(st, span<value_type>(ws.generated.data(), n * Ch));
                for (std::size_t i = 0; i < n * Ch; ++i) {
                    out[done * Ch + i] = inject_sum(in[done * Ch + i], ws.generated[i]);
                }
            }
            return frames;
        }
    };

    /// Controls: the generator's list as its own, a run that gives each block its part of every
    /// control, and the held form.
    template <std::size_t Ch, typename Generator, std::size_t Block, typename... Ports>
    class inject_forms<Ch, Generator, Block, control_list<Ports...>> : public inject_core<Ch, Generator, Block> {
        using core       = inject_core<Ch, Generator, Block>;
        using value_type = typename core::value_type;

      public:
        using core::core;
        constexpr inject_forms() noexcept = default;
        using typename core::state;
        using typename core::workspace;

        using controls = control_list<Ports...>; ///< the generator's control ports

        /// The input plus the generator's frames, a block at a time, with each control's view
        /// after `out`.
        std::size_t run(state& st, workspace& ws, span<const value_type> in, span<value_type> out,
                        typename Ports::input_view... cs) const noexcept {
            const std::size_t frames = in.size() / Ch;
            for (std::size_t done = 0; done < frames; done += Block) {
                const std::size_t n = std::min(Block, frames - done);
                this->generator().generate(st, span<value_type>(ws.generated.data(), n * Ch), cs.subspan(done, n)...);
                for (std::size_t i = 0; i < n * Ch; ++i) {
                    out[done * Ch + i] = inject_sum(in[done * Ch + i], ws.generated[i]);
                }
            }
            return frames;
        }

        /// The input plus the generator's frames, a block at a time, every control held: what a
        /// flush runs.
        std::size_t run_held(state& st, workspace& ws, span<const value_type> in, span<value_type> out) const noexcept {
            const std::size_t frames = in.size() / Ch;
            for (std::size_t done = 0; done < frames; done += Block) {
                const std::size_t n = std::min(Block, frames - done);
                this->generator().generate_held(st, span<value_type>(ws.generated.data(), n * Ch));
                for (std::size_t i = 0; i < n * Ch; ++i) {
                    out[done * Ch + i] = inject_sum(in[done * Ch + i], ws.generated[i]);
                }
            }
            return frames;
        }
    };

} // namespace detail


/// A generator's signal added to a `Ch`-channel port's audio, `Block` frames at a time.
template <std::size_t Ch, typename Generator, std::size_t Block = 64>
class inject : public detail::inject_forms<Ch, Generator, Block, typename generator_traits<Generator>::controls> {
    using forms = detail::inject_forms<Ch, Generator, Block, typename generator_traits<Generator>::controls>;

  public:
    using forms::forms;
    constexpr inject() noexcept = default;
};


/// `inject{generator}`: the channel count is the generator's port's, the block 64 frames.
template <typename Generator>
inject(const Generator&) -> inject<generator_traits<Generator>::output_port::channels, Generator>;

template <std::size_t Ch, typename Generator, std::size_t Block>
struct is_stage<inject<Ch, Generator, Block>> : std::true_type {};


CATENAE_END_NAMESPACE

#endif // CATENAE_INJECT_H
