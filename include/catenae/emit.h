/// @file emit.h
/// @brief `emit<Ch, Generator>`: a generator in a chain, one generated frame for each frame that arrives.
///
/// An `emit` puts a generator in a chain. The frames that arrive are counted and never read: they
/// are the generator's clock, and for each one it writes one generated frame, their values
/// discarded. A chain headed by an `emit` and in place is run over the buffer it fills,
/// `process(memory, buffer, buffer)`. Its state is the generator's, reached in a chain by
/// `stage_state<I>(state)`, and its output is not a response to its input, so a flush adds none.
/// A generator's controls are the emit's own: its `run` takes each control's view after `out` and
/// passes it to `generate`, and its `run_held`, which a flush runs, calls `generate_held`. An emit
/// of a generator with no control has neither, and no `controls` member. With no name on it, an
/// emit answers to its generator's type `G` as to its own: `stage<G>()` reaches it, and
/// `control<G, Unit>(values)` is its control. Where the generator has the whole of a design's
/// surface the emit has it too: made from that design alone it holds the generator so made, at
/// its default seed where it has one, and its `set_design()` is the generator's.
///
/// | Contract   |                                                                                         |
/// |------------|-----------------------------------------------------------------------------------------|
/// | Ports      | the generator's output port, in and out: interleaved audio, a spectrum or a control     |
/// | Controls   | the generator's, as its own; none where the generator has none                          |
/// | Ratio      | 1:1, in place, input group 1                                                            |
/// | Input      | counted, never read: the frames that arrive are the generator's clock                   |
/// | Configured | the generator, a trivially copyable constant; `generator()` reaches it                  |
/// | Found by   | its type, a name on it, or with no name its generator's type                            |
/// | Design     | the generator's `design_type`, `design()` and `set_design()`, whole or not at all       |
/// | State      | the generator's; `reset` is the generator's, or zero where the generator rests at zero  |
/// | Workspace  | none                                                                                    |
/// | Latency    | exactly 0                                                                               |
/// | Tail       | 0 frames: its output is not a response to its input                                     |
/// | Formats    | the generator's                                                                         |
///
/// Its requirements, @reqref{CAT-EMIT-001} to @reqref{CAT-EMIT-007}, are in
/// `requirements/emit.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_EMIT_H
#define CATENAE_EMIT_H

#include "catenae/generator_traits.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// What every emit has, whatever its generator's controls: all but its run.
    template <std::size_t Ch, typename Generator>
    class emit_core : public held_design<Generator, one_to_one_immediate> {
      protected:
        using traits = generator_traits<Generator>;
        static_assert(traits::opted_in, "catenae: an emit holds a generator: one that specialises is_generator");
        using port_type = typename traits::output_port;
        static_assert(port_type::channels == Ch, "catenae: an emit's channel count is its generator's port's");
        static_assert(std::is_same<typename port_type::output_view, span<typename port_type::value_type>>::value,
                      "catenae: an emit writes one span: interleaved audio, a spectrum or a control");
        using value_type = typename port_type::value_type;

      public:
        using input_port     = port_type;              ///< the generator's, counted and not read
        using output_port    = port_type;              ///< the generator's
        using generator_type = Generator;              ///< what it holds
        using state          = typename traits::state; ///< the generator's
        using workspace      = no_workspace;           ///< nothing

        /// An emit over `generator`.
        explicit constexpr emit_core(const Generator& generator) noexcept
        : m_generator(generator) {}

        /// An emit over a default generator, for one with nothing to configure.
        constexpr emit_core() noexcept
        : m_generator(Generator{}) {}

        /// An emit over the generator a design makes, where the generator has the whole of a design's
        /// surface: the generator as its own constructor makes it from that design alone, so at its default
        /// seed where it has one. The design is given as its own type, with no conversion.
        template <typename D, std::enable_if_t<is_design_of<D, Generator>::value, int> = 0>
        explicit constexpr emit_core(const D& design) noexcept(
            std::is_nothrow_constructible<Generator, const D&>::value)
        : m_generator(Generator(design)) {}

        /// The generator.
        constexpr const Generator& generator() const noexcept {
            return m_generator;
        }

        /// The generator, to change between calls.
        constexpr Generator& generator() noexcept {
            return m_generator;
        }

        /// The generator's design, where it has the whole of a design's surface.
        template <typename G                                                                               = Generator,
                  std::enable_if_t<std::is_same<G, Generator>::value && has_design_surface<G>::value, int> = 0>
        constexpr decltype(auto) design() const noexcept {
            return m_generator.design();
        }

        /// A new design for the generator, where it has that surface: the generator's own `set_design()`, which
        /// keeps what its design does not hold, a seed among them. Between calls only.
        template <typename G                                                                               = Generator,
                  std::enable_if_t<std::is_same<G, Generator>::value && has_design_surface<G>::value, int> = 0>
        constexpr void set_design(const typename G::design_type& design) noexcept {
            m_generator.set_design(design);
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

    /// An emit's run, chosen by its generator's list of controls.
    template <std::size_t Ch, typename Generator, typename List>
    class emit_forms;

    /// No control: one run, of four arguments, and no `controls` member.
    template <std::size_t Ch, typename Generator>
    class emit_forms<Ch, Generator, control_list<>> : public emit_core<Ch, Generator> {
        using core       = emit_core<Ch, Generator>;
        using port_type  = typename core::port_type;
        using value_type = typename core::value_type;

      public:
        using core::core;
        constexpr emit_forms() noexcept = default;
        using typename core::state;
        using typename core::workspace;

        /// As many generated frames as arrived; what arrived is not read.
        std::size_t run(state& st, workspace&, span<const value_type> in, span<value_type> out) const noexcept {
            const std::size_t frames = in.size() / port_type::values_per_frame;
            this->generator().generate(st, out.first(frames * port_type::values_per_frame));
            return frames;
        }
    };

    /// Controls: the generator's list as its own, a run that takes exactly their views, and the
    /// held form.
    template <std::size_t Ch, typename Generator, typename... Ports>
    class emit_forms<Ch, Generator, control_list<Ports...>> : public emit_core<Ch, Generator> {
        using core       = emit_core<Ch, Generator>;
        using port_type  = typename core::port_type;
        using value_type = typename core::value_type;

      public:
        using core::core;
        constexpr emit_forms() noexcept = default;
        using typename core::state;
        using typename core::workspace;

        using controls = control_list<Ports...>; ///< the generator's control ports

        /// As many generated frames as arrived, with each control's view after `out`.
        std::size_t run(state& st, workspace&, span<const value_type> in, span<value_type> out,
                        typename Ports::input_view... cs) const noexcept {
            const std::size_t frames = in.size() / port_type::values_per_frame;
            this->generator().generate(st, out.first(frames * port_type::values_per_frame), cs...);
            return frames;
        }

        /// As many generated frames as arrived, every control held: what a flush runs.
        std::size_t run_held(state& st, workspace&, span<const value_type> in, span<value_type> out) const noexcept {
            const std::size_t frames = in.size() / port_type::values_per_frame;
            this->generator().generate_held(st, out.first(frames * port_type::values_per_frame));
            return frames;
        }
    };

} // namespace detail


/// A generator over a `Ch`-channel port in a chain: the input is its clock.
template <std::size_t Ch, typename Generator>
class emit : public detail::emit_forms<Ch, Generator, detail::generator_controls_t<Generator>> {
    using forms = detail::emit_forms<Ch, Generator, detail::generator_controls_t<Generator>>;

  public:
    using forms::forms;
    constexpr emit() noexcept = default;

    static constexpr bool is_in_place = true;
};


/// `emit{generator}`: the channel count is the generator's port's.
template <typename Generator>
emit(const Generator&) -> emit<generator_traits<Generator>::output_port::channels, Generator>;

template <std::size_t Ch, typename Generator>
struct is_stage<emit<Ch, Generator>> : std::true_type {};

/// An emit holds a view when its generator does.
template <std::size_t Ch, typename Generator>
struct holds_view<emit<Ch, Generator>> : holds_view<Generator> {};


namespace detail {

    /// A chain finds an emit by its generator's type too.
    template <std::size_t Ch, typename Generator>
    struct holds_a<Generator, emit<Ch, Generator>> : std::true_type {};

    /// And an emit's controls are found by it.
    template <std::size_t Ch, typename Generator>
    struct entry_key<emit<Ch, Generator>> {
        using type = Generator;
    };

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_EMIT_H
