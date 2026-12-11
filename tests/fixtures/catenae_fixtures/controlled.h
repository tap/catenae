/// @file controlled.h
/// @brief The battery's fixture stages with a control or an event, each also broken in one way.
//
// Copyright 2026 Timothy Place
//
// The stages the control battery runs (docs/design/control.md 3.9, 3.11 and 4.2): the simplest
// arithmetic that shows a control taken once a frame, held, clamped and reset, and an event
// taken at a split. Each check of the generic harness is run on one of them broken in the one
// way that check exists to find. They are test code, not library code: float, interleaved.
//
//   swept<Ch, Flaw>       1:1, a frame late and scaled by a level control: y[n] = g[n] x[n - 1],
//                         where g is the control clamped to [0, 4], 0 for a value that is not a
//                         number, and at rest 1. Its state counts each frame's derivation of g,
//                         so that a test sees it made once a frame for every channel. Flaw is
//                         none, or the one thing it gets wrong:
//                           cut          the call's first control value for every frame of it
//                           scaled       g a little more than the control under any value
//                           held_at_rest run_held at the rest value, not the last one
//                           unclamped    the control taken as it is
//                           reset_reads  reset scales the last frame by zero, so garbage stays
//   fixed_delay<Ch>       the stage swept is for a control that does not move: y[n] = g x[n - 1]
//   two_controls<Ch>      1:1, scaled by a level and offset by a phase: two controls, two units
//   envelope<Ch, Grid>    1:1, scaled by a level that decays by half every 16 frames; its event,
//                         trigger, sets the level to 1. With Grid the event waits for the fourth
//                         frame of a call, a grid of the call's and not the input's, so it is
//                         broken in the way the event check exists to find.
//   counter<Ch>           a generator: frame n is n on every channel; its event, jump, sets
//                         the next frame's value to 100.
//   leveled<Ch>           a generator with a control: frame n is g[n] n on every channel, g the
//                         level control clamped as swept's, and at rest the level it is made
//                         with, 1 unless given. Its state counts each frame's derivation of g.
//   counted<Ch>           leveled's design for a control that does not move: frame n is g n.
//   sloped<Ch>            a generator with two controls of two units: frame n is a[n] n + b[n],
//                         a a level and b a phase, at rest 1 and 0.

#ifndef CATENAE_TESTS_FIXTURES_CATENAE_FIXTURES_CONTROLLED_H
#define CATENAE_TESTS_FIXTURES_CATENAE_FIXTURES_CONTROLLED_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "catenae/generator_traits.h"
#include "catenae/one_to_one.h"
#include "catenae/port.h"
#include "catenae/ratio.h"
#include "catenae/span.h"
#include "catenae/stage_traits.h"
#include "catenae/unit.h"

namespace catenae_fixtures {

    /// What a broken `swept` gets wrong.
    enum class flaw {
        none,         ///< nothing
        cut,          ///< the call's first control value for every frame of it
        scaled,       ///< g a little more than the control
        held_at_rest, ///< run_held at the rest value
        unclamped,    ///< the control taken as it is
        reset_reads   ///< reset scales the last frame by zero
    };


    /// The clamp a control of `swept` meets: [0, 4], and 0 for a value that is not a number.
    inline float swept_clamp(float c) noexcept {
        return c >= 0.0f ? (c <= 4.0f ? c : 4.0f) : 0.0f;
    }


    /// A frame late and scaled by a level control, once a frame for every channel.
    template <std::size_t Ch, flaw Flaw = flaw::none>
    class swept : public catenae::one_to_one {
      public:
        using input_port  = catenae::port<float, Ch>;
        using output_port = catenae::port<float, Ch>;
        using controls    = catenae::control_list<catenae::control_port<float, catenae::unit::level>>;
        static constexpr bool           is_in_place       = true;
        static constexpr bool           has_exact_latency = true;
        static constexpr catenae::ratio exact_latency{1, 1};

        struct state {
            std::array<float, Ch> previous;    // the last frame
            float                 g;           // the last frame's g, or the rest value
            std::uint32_t         derivations; // frames whose g was derived
        };

        using workspace = catenae::no_workspace;

        void reset(state& st) const noexcept {
            for (float& x : st.previous) {
                x = Flaw == flaw::reset_reads ? x * 0.0f : 0.0f;
            }
            st.g           = 1.0f;
            st.derivations = 0;
        }

        std::size_t run(state& st, workspace&, catenae::span<const float> in, catenae::span<float> out,
                        catenae::span<const float> level) const noexcept {
            const std::size_t frames = in.size() / Ch;
            for (std::size_t frame = 0; frame < frames; ++frame) {
                const float c = Flaw == flaw::cut ? level[0] : level[frame];
                st.g          = derive(c);
                ++st.derivations;
                step(st, in, out, frame);
            }
            return frames;
        }

        std::size_t run_held(state& st, workspace&, catenae::span<const float> in,
                             catenae::span<float> out) const noexcept {
            if (Flaw == flaw::held_at_rest) {
                st.g = 1.0f;
            }
            const std::size_t frames = in.size() / Ch;
            for (std::size_t frame = 0; frame < frames; ++frame) {
                step(st, in, out, frame);
            }
            return frames;
        }

        static constexpr catenae::stage_latency latency() noexcept {
            return {1.0f, 0.0f};
        }

        static constexpr std::size_t tail_frames() noexcept {
            return 1;
        }

        static constexpr std::size_t practical_tail_frames() noexcept {
            return 1;
        }

        static constexpr float flush_residue() noexcept {
            return 0.0f;
        }

      private:
        static float derive(float c) noexcept {
            if (Flaw == flaw::unclamped) {
                return c;
            }
            const float g = swept_clamp(c);
            return Flaw == flaw::scaled ? g * (1.0f + 1.0f / 1024.0f) : g;
        }

        static void step(state& st, catenae::span<const float> in, catenae::span<float> out,
                         std::size_t frame) noexcept {
            for (std::size_t c = 0; c < Ch; ++c) {
                const float x       = in[frame * Ch + c]; // read before writing: out may be in
                out[frame * Ch + c] = st.g * st.previous[c];
                st.previous[c]      = x;
            }
        }
    };


    /// A frame late and scaled by a level it is made with: swept's design for a control that
    /// does not move.
    template <std::size_t Ch>
    class fixed_delay : public catenae::one_to_one {
      public:
        using input_port                                  = catenae::port<float, Ch>;
        using output_port                                 = catenae::port<float, Ch>;
        static constexpr bool           is_in_place       = true;
        static constexpr bool           has_exact_latency = true;
        static constexpr catenae::ratio exact_latency{1, 1};
        static constexpr bool           rests_at_zero = true;

        struct state {
            std::array<float, Ch> previous;
        };

        using workspace = catenae::no_workspace;

        explicit constexpr fixed_delay(float g) noexcept
        : m_g(g) {}

        std::size_t run(state& st, workspace&, catenae::span<const float> in, catenae::span<float> out) const noexcept {
            const std::size_t frames = in.size() / Ch;
            for (std::size_t frame = 0; frame < frames; ++frame) {
                for (std::size_t c = 0; c < Ch; ++c) {
                    const float x       = in[frame * Ch + c];
                    out[frame * Ch + c] = m_g * st.previous[c];
                    st.previous[c]      = x;
                }
            }
            return frames;
        }

        static constexpr catenae::stage_latency latency() noexcept {
            return {1.0f, 0.0f};
        }

        static constexpr std::size_t tail_frames() noexcept {
            return 1;
        }

        static constexpr std::size_t practical_tail_frames() noexcept {
            return 1;
        }

        static constexpr float flush_residue() noexcept {
            return 0.0f;
        }

      private:
        float m_g;
    };


    /// Scaled by a level and offset by a phase: a stage with two controls of two units.
    template <std::size_t Ch>
    class two_controls : public catenae::one_to_one_immediate {
      public:
        using input_port                  = catenae::port<float, Ch>;
        using output_port                 = catenae::port<float, Ch>;
        using controls                    = catenae::control_list<catenae::control_port<float, catenae::unit::level>,
                                                                  catenae::control_port<float, catenae::unit::phase>>;
        static constexpr bool is_in_place = true;

        struct state {
            float level; // the last frame's, or 1
            float phase; // the last frame's, or 0
        };

        using workspace = catenae::no_workspace;

        void reset(state& st) const noexcept {
            st.level = 1.0f;
            st.phase = 0.0f;
        }

        std::size_t run(state& st, workspace& ws, catenae::span<const float> in, catenae::span<float> out,
                        catenae::span<const float> level, catenae::span<const float> phase) const noexcept {
            const std::size_t frames = in.size() / Ch;
            for (std::size_t frame = 0; frame < frames; ++frame) {
                st.level = level[frame];
                st.phase = phase[frame];
                run_held(st, ws, in.subspan(frame * Ch, Ch), out.subspan(frame * Ch, Ch));
            }
            return frames;
        }

        std::size_t run_held(state& st, workspace&, catenae::span<const float> in,
                             catenae::span<float> out) const noexcept {
            for (std::size_t i = 0; i < in.size(); ++i) {
                out[i] = st.level * in[i] + st.phase;
            }
            return in.size() / Ch;
        }
    };


    /// Scaled by a level that decays by half every 16 frames, and set to 1 by its event.
    template <std::size_t Ch, bool Grid = false>
    class envelope : public catenae::one_to_one_immediate {
      public:
        using input_port                    = catenae::port<float, Ch>;
        using output_port                   = catenae::port<float, Ch>;
        static constexpr bool is_in_place   = true;
        static constexpr bool rests_at_zero = true;

        struct state {
            float         level;   // the level the next frame is scaled by
            std::uint32_t pending; // with Grid: a trigger not yet taken
        };

        using workspace = catenae::no_workspace;

        /// The event: the level is 1 from the next frame the stage runs.
        void trigger(state& st) const noexcept {
            if (Grid) {
                st.pending = 1;
            }
            else {
                st.level = 1.0f;
            }
        }

        std::size_t run(state& st, workspace&, catenae::span<const float> in, catenae::span<float> out) const noexcept {
            const std::size_t frames = in.size() / Ch;
            for (std::size_t frame = 0; frame < frames; ++frame) {
                if (Grid && st.pending != 0 && frame == 3) {
                    st.level   = 1.0f;
                    st.pending = 0;
                }
                for (std::size_t c = 0; c < Ch; ++c) {
                    out[frame * Ch + c] = st.level * in[frame * Ch + c];
                }
                st.level *= 0.957603281f; // 2^(-1/16)
            }
            return frames;
        }
    };


    /// A generator: frame n is n on every channel, until its event moves it to 100.
    template <std::size_t Ch>
    class counter {
      public:
        using output_port                   = catenae::port<float, Ch>;
        static constexpr bool rests_at_zero = true;

        struct state {
            float next; // the next frame's value
        };

        /// The event: the next frame is 100.
        void jump(state& st) const noexcept {
            st.next = 100.0f;
        }

        void generate(state& st, catenae::span<float> out) const noexcept {
            for (std::size_t frame = 0; frame < out.size() / Ch; ++frame) {
                for (std::size_t c = 0; c < Ch; ++c) {
                    out[frame * Ch + c] = st.next;
                }
                st.next += 1.0f;
            }
        }
    };


    /// A generator with a level control: frame n is g[n] n, once a frame for every channel.
    template <std::size_t Ch>
    class leveled {
      public:
        using output_port = catenae::port<float, Ch>;
        using controls    = catenae::control_list<catenae::control_port<float, catenae::unit::level>>;

        struct state {
            float         frame;       // the next frame's index
            float         g;           // the last frame's g
            std::uint32_t derivations; // frames whose g was derived
        };

        /// At rest at level 1.
        constexpr leveled() noexcept = default;

        /// At rest at `level`: what the held form takes before any frame.
        explicit constexpr leveled(float level) noexcept
        : m_level(level) {}

        void reset(state& st) const noexcept {
            st.frame       = 0.0f;
            st.g           = m_level;
            st.derivations = 0;
        }

        void generate(state& st, catenae::span<float> out, catenae::span<const float> level) const noexcept {
            for (std::size_t frame = 0; frame < out.size() / Ch; ++frame) {
                st.g = swept_clamp(level[frame]);
                ++st.derivations;
                step(st, out, frame);
            }
        }

        void generate_held(state& st, catenae::span<float> out) const noexcept {
            if (st.derivations == 0) {
                st.g = m_level; // the design set after a reset and before any frame
            }
            for (std::size_t frame = 0; frame < out.size() / Ch; ++frame) {
                step(st, out, frame);
            }
        }

      private:
        static void step(state& st, catenae::span<float> out, std::size_t frame) noexcept {
            for (std::size_t c = 0; c < Ch; ++c) {
                out[frame * Ch + c] = st.g * st.frame;
            }
            st.frame += 1.0f;
        }

        float m_level = 1.0f;
    };


    /// leveled's design for a control that does not move: frame n is g n.
    template <std::size_t Ch>
    class counted {
      public:
        using output_port                   = catenae::port<float, Ch>;
        static constexpr bool rests_at_zero = true;

        struct state {
            float frame; // the next frame's index
        };

        explicit constexpr counted(float g) noexcept
        : m_g(g) {}

        void generate(state& st, catenae::span<float> out) const noexcept {
            for (std::size_t frame = 0; frame < out.size() / Ch; ++frame) {
                for (std::size_t c = 0; c < Ch; ++c) {
                    out[frame * Ch + c] = m_g * st.frame;
                }
                st.frame += 1.0f;
            }
        }

      private:
        float m_g;
    };


    /// A generator with a level and a phase control: frame n is a[n] n + b[n].
    template <std::size_t Ch>
    class sloped {
      public:
        using output_port = catenae::port<float, Ch>;
        using controls    = catenae::control_list<catenae::control_port<float, catenae::unit::level>,
                                                  catenae::control_port<float, catenae::unit::phase>>;

        struct state {
            float frame; // the next frame's index
            float a;     // the last frame's level, or 1
            float b;     // the last frame's phase, or 0
        };

        void reset(state& st) const noexcept {
            st.frame = 0.0f;
            st.a     = 1.0f;
            st.b     = 0.0f;
        }

        void generate(state& st, catenae::span<float> out, catenae::span<const float> level,
                      catenae::span<const float> phase) const noexcept {
            for (std::size_t frame = 0; frame < out.size() / Ch; ++frame) {
                st.a = level[frame];
                st.b = phase[frame];
                generate_held(st, out.subspan(frame * Ch, Ch));
            }
        }

        void generate_held(state& st, catenae::span<float> out) const noexcept {
            for (std::size_t frame = 0; frame < out.size() / Ch; ++frame) {
                for (std::size_t c = 0; c < Ch; ++c) {
                    out[frame * Ch + c] = st.a * st.frame + st.b;
                }
                st.frame += 1.0f;
            }
        }
    };

} // namespace catenae_fixtures


namespace catenae {

    template <std::size_t Ch, catenae_fixtures::flaw Flaw>
    struct is_stage<catenae_fixtures::swept<Ch, Flaw>> : std::true_type {};

    template <std::size_t Ch>
    struct is_stage<catenae_fixtures::fixed_delay<Ch>> : std::true_type {};

    template <std::size_t Ch>
    struct is_stage<catenae_fixtures::two_controls<Ch>> : std::true_type {};

    template <std::size_t Ch, bool Grid>
    struct is_stage<catenae_fixtures::envelope<Ch, Grid>> : std::true_type {};

    template <std::size_t Ch>
    struct is_generator<catenae_fixtures::counter<Ch>> : std::true_type {};

    template <std::size_t Ch>
    struct is_generator<catenae_fixtures::leveled<Ch>> : std::true_type {};

    template <std::size_t Ch>
    struct is_generator<catenae_fixtures::counted<Ch>> : std::true_type {};

    template <std::size_t Ch>
    struct is_generator<catenae_fixtures::sloped<Ch>> : std::true_type {};

} // namespace catenae

#endif // CATENAE_TESTS_FIXTURES_CATENAE_FIXTURES_CONTROLLED_H
