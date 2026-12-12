/// @file keyed.h
/// @brief The battery's fixture stages with a key, one of them also broken in one way.
//
// Copyright 2026 Timothy Place
//
// The stages the key's battery runs (docs/design/key.md section 3): the simplest arithmetic
// that shows a key read a frame at a time on each of its channels, silent in a held run, and
// carried beside a control. They are test code, not library code: interleaved, in any format
// whose storage adds, a fixed format's sum saturating.
//
//   added<S, Ch, K, Held>   1:1, no latency: y[n][c] = x[n][c] + k[n][c % K] + k[n - 1][c % K] / 2,
//                           where k is the key, silent in a held run, and k[-1] is 0. Its tail
//                           is the one frame the half of the last key frame comes out in. Held
//                           is false, or true for the one thing it gets wrong: its held run
//                           repeats the last key frame, as if the key were held and not silent.
//   ducked<Ch, K>           added's sum scaled by a level control: y = g (x + k + k' / 2), g the
//                           control clamped as swept's, at rest 1. A stage with a key and a
//                           control, whose run takes the key first.

#ifndef CATENAE_TESTS_FIXTURES_CATENAE_FIXTURES_KEYED_H
#define CATENAE_TESTS_FIXTURES_CATENAE_FIXTURES_KEYED_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>

#include "catenae/one_to_one.h"
#include "catenae/port.h"
#include "catenae/ratio.h"
#include "catenae/sample_format.h"
#include "catenae/span.h"
#include "catenae/stage_traits.h"
#include "catenae/unit.h"
#include "catenae_fixtures/controlled.h"

namespace catenae_fixtures {

    /// added's arithmetic on a format's storage: a float's sum, or a fixed format's saturating.
    template <typename V>
    struct key_sum {
        static V of(V x, V k, V previous) noexcept {
            if constexpr (std::is_floating_point<V>::value) {
                return x + k + previous * V{0.5};
            }
            else {
                const std::int64_t s = static_cast<std::int64_t>(x) + static_cast<std::int64_t>(k)
                                       + (static_cast<std::int64_t>(previous) / 2);
                const std::int64_t hi = std::numeric_limits<V>::max();
                const std::int64_t lo = std::numeric_limits<V>::min();
                return static_cast<V>(s > hi ? hi : (s < lo ? lo : s));
            }
        }
    };


    /// A stage that adds its key, and half of the key's last frame, to its input.
    template <typename S, std::size_t Ch, std::size_t K, bool Held = false>
    class added : public catenae::one_to_one {
      public:
        using input_port                                  = catenae::port<S, Ch>;
        using output_port                                 = catenae::port<S, Ch>;
        using key_port                                    = catenae::port<S, K>;
        using value_type                                  = catenae::storage_t<S>;
        static constexpr bool           is_in_place       = true;
        static constexpr bool           rests_at_zero     = true;
        static constexpr bool           has_exact_latency = true;
        static constexpr catenae::ratio exact_latency{0, 1};

        struct state {
            std::array<value_type, K> previous; // the key's last frame
        };

        using workspace = catenae::no_workspace;

        std::size_t run(state& st, workspace&, catenae::span<const value_type> in, catenae::span<value_type> out,
                        catenae::span<const value_type> key) const noexcept {
            const std::size_t frames = in.size() / Ch;
            for (std::size_t frame = 0; frame < frames; ++frame) {
                step(st, in, out, key.data() + (frame * K), frame);
            }
            return frames;
        }

        std::size_t run_held(state& st, workspace&, catenae::span<const value_type> in,
                             catenae::span<value_type> out) const noexcept {
            const std::size_t frames = in.size() / Ch;
            for (std::size_t frame = 0; frame < frames; ++frame) {
                const std::array<value_type, K> silent{};
                const std::array<value_type, K> last = st.previous;
                step(st, in, out, Held ? last.data() : silent.data(), frame);
            }
            return frames;
        }

        static constexpr catenae::stage_latency latency() noexcept {
            return {0.0f, 0.0f};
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
        static void step(state& st, catenae::span<const value_type> in, catenae::span<value_type> out,
                         const value_type* key, std::size_t frame) noexcept {
            for (std::size_t c = 0; c < Ch; ++c) {
                out[(frame * Ch) + c] = key_sum<value_type>::of(in[(frame * Ch) + c], key[c % K], st.previous[c % K]);
            }
            for (std::size_t k = 0; k < K; ++k) {
                st.previous[k] = key[k];
            }
        }
    };


    /// added's sum scaled by a level control: a stage with a key and a control.
    template <std::size_t Ch, std::size_t K>
    class ducked : public catenae::one_to_one {
      public:
        using input_port  = catenae::port<float, Ch>;
        using output_port = catenae::port<float, Ch>;
        using key_port    = catenae::port<float, K>;
        using controls    = catenae::control_list<catenae::control_port<float, catenae::unit::level>>;
        static constexpr bool           is_in_place       = true;
        static constexpr bool           has_exact_latency = true;
        static constexpr catenae::ratio exact_latency{0, 1};

        struct state {
            std::array<float, K> previous; // the key's last frame
            float                g;        // the last frame's g, or the rest value
        };

        using workspace = catenae::no_workspace;

        void reset(state& st) const noexcept {
            st.previous = {};
            st.g        = 1.0f;
        }

        std::size_t run(state& st, workspace&, catenae::span<const float> in, catenae::span<float> out,
                        catenae::span<const float> key, catenae::span<const float> level) const noexcept {
            const std::size_t frames = in.size() / Ch;
            for (std::size_t frame = 0; frame < frames; ++frame) {
                st.g = swept_clamp(level[frame]);
                step(st, in, out, key.data() + (frame * K), frame);
            }
            return frames;
        }

        std::size_t run_held(state& st, workspace&, catenae::span<const float> in,
                             catenae::span<float> out) const noexcept {
            const std::array<float, K> silent{};
            const std::size_t          frames = in.size() / Ch;
            for (std::size_t frame = 0; frame < frames; ++frame) {
                step(st, in, out, silent.data(), frame);
            }
            return frames;
        }

        static constexpr catenae::stage_latency latency() noexcept {
            return {0.0f, 0.0f};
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
        static void step(state& st, catenae::span<const float> in, catenae::span<float> out, const float* key,
                         std::size_t frame) noexcept {
            for (std::size_t c = 0; c < Ch; ++c) {
                out[(frame * Ch) + c] = st.g * key_sum<float>::of(in[(frame * Ch) + c], key[c % K], st.previous[c % K]);
            }
            for (std::size_t k = 0; k < K; ++k) {
                st.previous[k] = key[k];
            }
        }
    };

} // namespace catenae_fixtures


namespace catenae {

    template <typename S, std::size_t Ch, std::size_t K, bool Held>
    struct is_stage<catenae_fixtures::added<S, Ch, K, Held>> : std::true_type {};

    template <std::size_t Ch, std::size_t K>
    struct is_stage<catenae_fixtures::ducked<Ch, K>> : std::true_type {};

} // namespace catenae

#endif // CATENAE_TESTS_FIXTURES_CATENAE_FIXTURES_KEYED_H
