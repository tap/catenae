/// @file overlay.h
/// @brief `overlay<Ch, Generator, Chunk>`: a generator's signal added to the audio passing through.
///
/// An `overlay` adds to each sample of its input the generator's sample for that frame: a pilot
/// tone, a noise floor, a test signal under a programme. A call is taken a chunk at a time: the
/// generator writes `Chunk` frames (64 unless given) into the workspace, and they are added to the
/// input, plainly in floating point and saturated at the format's limits in a fixed format. The
/// generator's signal is not a response to the input, so an overlay has no latency and no tail. A
/// generator's controls are the overlay's own: its `run` takes each control's view after `out` and
/// gives each chunk its part of every one, and its `run_held`, which a flush runs, calls
/// `generate_held`. An overlay of a generator with no control has neither, and no `controls`.
/// With no name on it, an overlay answers to its generator's type `G` as to its own: `stage<G>()`
/// reaches it, and `control<G, Unit>(values)` is its control. Where the generator has the whole of
/// a design's surface the overlay has it too: made from that design alone it holds the generator
/// so made, at its default seed where it has one, and its `set_design()` is the generator's.
///
/// | Contract   |                                                                              |
/// |------------|------------------------------------------------------------------------------|
/// | Ports      | the generator's output port, in and out: `port<S, Ch>`, interleaved          |
/// | Controls   | the generator's, as its own, each chunk given its part of each               |
/// | Ratio      | 1:1, in place, input group 1                                                 |
/// | Configured | the generator, a trivially copyable constant; `generator()` reaches it       |
/// | Found by   | its type, a name on it, or with no name its generator's type                 |
/// | Design     | the generator's `design_type`, `design()` and `set_design()`, or none        |
/// | State      | the generator's; `reset` is the generator's, or zero where it rests at zero  |
/// | Workspace  | `Chunk` generated frames, 64 unless given: a call is taken a chunk at a time |
/// | Latency    | exactly 0                                                                    |
/// | Tail       | 0 frames: the generator's signal is not a response to the input              |
/// | Formats    | the generator's; in a fixed format the sum saturates at the format's limits  |
///
/// Its requirements, @reqref{CAT-OVERLAY-001} to @reqref{CAT-OVERLAY-007}, are in
/// `requirements/overlay.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_OVERLAY_H
#define CATENAE_OVERLAY_H

#include "catenae/generator_traits.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// Whether a port is `port<S, Ch>`, interleaved: what overlay adds into.
    template <typename Port>
    struct is_interleaved_audio : std::false_type {};

    template <typename S, std::size_t Ch>
    struct is_interleaved_audio<port<S, Ch, layout::interleaved>> : std::true_type {};

    /// `a + b` in a port's value type: plain in floating point, saturated in a fixed format.
    template <typename V>
    constexpr V overlay_sum(V a, V b) noexcept {
        if constexpr (std::is_floating_point<V>::value) {
            return a + b;
        }
        else {
            return clamp_sat<V>(std::int64_t{a} + std::int64_t{b});
        }
    }

    /// What every overlay has, whatever its generator's controls: all but its run.
    template <std::size_t Ch, typename Generator, std::size_t Chunk>
    class overlay_core : public held_design<Generator, one_to_one_immediate> {
      protected:
        using traits = generator_traits<Generator>;
        static_assert(traits::opted_in, "catenae: an overlay holds a generator: one that specialises is_generator");
        using port_type = typename traits::output_port;
        static_assert(is_interleaved_audio<port_type>::value,
                      "catenae: an overlay adds into interleaved audio, port<S, Ch>");
        static_assert(port_type::channels == Ch, "catenae: an overlay's channel count is its generator's port's");
        static_assert(Chunk >= 1, "catenae: an overlay's chunk is at least one frame");
        using value_type = typename port_type::value_type;

      public:
        using input_port     = port_type;              ///< what the generator's signal is added to
        using output_port    = port_type;              ///< the same
        using generator_type = Generator;              ///< what it holds
        using state          = typename traits::state; ///< the generator's

        /// One chunk of the generator's frames.
        struct workspace {
            std::array<value_type, Chunk * Ch> generated; ///< what the generator wrote for this chunk
        };

        /// An overlay over `generator`.
        explicit constexpr overlay_core(const Generator& generator) noexcept
        : m_generator(generator) {}

        /// An overlay over a default generator, for one with nothing to configure.
        constexpr overlay_core() noexcept
        : m_generator(Generator{}) {}

        /// An overlay over the generator a design makes, where the generator has the whole of a design's
        /// surface: the generator as its own constructor makes it from that design alone, so at its default
        /// seed where it has one. The design is given as its own type, with no conversion.
        template <typename D, std::enable_if_t<is_design_of<D, Generator>::value, int> = 0>
        explicit constexpr overlay_core(const D& design) noexcept(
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

    /// An overlay's run, chosen by its generator's list of controls.
    template <std::size_t Ch, typename Generator, std::size_t Chunk, typename List>
    class overlay_forms;

    /// No control: one run, of four arguments, and no `controls` member.
    template <std::size_t Ch, typename Generator, std::size_t Chunk>
    class overlay_forms<Ch, Generator, Chunk, control_list<>> : public overlay_core<Ch, Generator, Chunk> {
        using core       = overlay_core<Ch, Generator, Chunk>;
        using value_type = typename core::value_type;

      public:
        using core::core;
        constexpr overlay_forms() noexcept = default;
        using typename core::state;
        using typename core::workspace;

        /// The input plus the generator's frames, a chunk at a time.
        std::size_t run(state& st, workspace& ws, span<const value_type> in, span<value_type> out) const noexcept {
            const std::size_t frames = in.size() / Ch;
            for (std::size_t done = 0; done < frames; done += Chunk) {
                const std::size_t n = std::min(Chunk, frames - done);
                this->generator().generate(st, span<value_type>(ws.generated.data(), n * Ch));
                for (std::size_t i = 0; i < n * Ch; ++i) {
                    out[done * Ch + i] = overlay_sum(in[done * Ch + i], ws.generated[i]);
                }
            }
            return frames;
        }
    };

    /// Controls: the generator's list as its own, a run that gives each chunk its part of every
    /// control, and the held form.
    template <std::size_t Ch, typename Generator, std::size_t Chunk, typename... Ports>
    class overlay_forms<Ch, Generator, Chunk, control_list<Ports...>> : public overlay_core<Ch, Generator, Chunk> {
        using core       = overlay_core<Ch, Generator, Chunk>;
        using value_type = typename core::value_type;

      public:
        using core::core;
        constexpr overlay_forms() noexcept = default;
        using typename core::state;
        using typename core::workspace;

        using controls = control_list<Ports...>; ///< the generator's control ports

        /// The input plus the generator's frames, a chunk at a time, with each control's view
        /// after `out`.
        std::size_t run(state& st, workspace& ws, span<const value_type> in, span<value_type> out,
                        typename Ports::input_view... cs) const noexcept {
            const std::size_t frames = in.size() / Ch;
            for (std::size_t done = 0; done < frames; done += Chunk) {
                const std::size_t n = std::min(Chunk, frames - done);
                this->generator().generate(st, span<value_type>(ws.generated.data(), n * Ch), cs.subspan(done, n)...);
                for (std::size_t i = 0; i < n * Ch; ++i) {
                    out[done * Ch + i] = overlay_sum(in[done * Ch + i], ws.generated[i]);
                }
            }
            return frames;
        }

        /// The input plus the generator's frames, a chunk at a time, every control held: what a
        /// flush runs.
        std::size_t run_held(state& st, workspace& ws, span<const value_type> in, span<value_type> out) const noexcept {
            const std::size_t frames = in.size() / Ch;
            for (std::size_t done = 0; done < frames; done += Chunk) {
                const std::size_t n = std::min(Chunk, frames - done);
                this->generator().generate_held(st, span<value_type>(ws.generated.data(), n * Ch));
                for (std::size_t i = 0; i < n * Ch; ++i) {
                    out[done * Ch + i] = overlay_sum(in[done * Ch + i], ws.generated[i]);
                }
            }
            return frames;
        }
    };

} // namespace detail


/// A generator's signal added to a `Ch`-channel port's audio, `Chunk` frames at a time.
template <std::size_t Ch, typename Generator, std::size_t Chunk = 64>
class overlay : public detail::overlay_forms<Ch, Generator, Chunk, detail::generator_controls_t<Generator>> {
    using forms = detail::overlay_forms<Ch, Generator, Chunk, detail::generator_controls_t<Generator>>;

  public:
    using forms::forms;
    constexpr overlay() noexcept = default;

    static constexpr bool is_in_place = true;
};


/// `overlay{generator}`: the channel count is the generator's port's, the chunk 64 frames.
template <typename Generator>
overlay(const Generator&) -> overlay<generator_traits<Generator>::output_port::channels, Generator>;

template <std::size_t Ch, typename Generator, std::size_t Chunk>
struct is_stage<overlay<Ch, Generator, Chunk>> : std::true_type {};

/// An overlay holds a view when its generator does.
template <std::size_t Ch, typename Generator, std::size_t Chunk>
struct holds_view<overlay<Ch, Generator, Chunk>> : holds_view<Generator> {};


namespace detail {

    /// A chain finds an overlay by its generator's type too.
    template <std::size_t Ch, typename Generator, std::size_t Chunk>
    struct holds_a<Generator, overlay<Ch, Generator, Chunk>> : std::true_type {};

    /// And an overlay's controls are found by it.
    template <std::size_t Ch, typename Generator, std::size_t Chunk>
    struct entry_key<overlay<Ch, Generator, Chunk>> {
        using type = Generator;
    };

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_OVERLAY_H
