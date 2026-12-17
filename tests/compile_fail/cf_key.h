/// @file cf_key.h
/// @brief A conforming stage with a key for the compile-fail battery, each part a knob.
//
// Copyright 2026 Timothy Place
//
// A case defines one or more of these before including this file, and only when
// CATENAE_CF_CONTROL is not defined, so that its control is this stage as it stands:
//
//   CF_KEY_PORT       the stage's key_port, in place of one channel of float
//   CF_OMIT_RUN       leaves out its run with the key's view
//   CF_OMIT_RUN_HELD  leaves out its run_held
//   CF_RUN_OF_FOUR    adds a run of four arguments
//   CF_INPUT_GROUP    its input group, in place of 1, and then not in place
//
// `keyed_on<Port, Key>` is the stage over another port, a spectrum's among them: it copies its
// input, and `keyed_stage` is it over one channel of float.

#ifndef CATENAE_TESTS_COMPILE_FAIL_CF_KEY_H
#define CATENAE_TESTS_COMPILE_FAIL_CF_KEY_H

#include <cstddef>
#include <type_traits>

#include "catenae/port.h"
#include "catenae/ratio.h"
#include "catenae/span.h"
#include "catenae/stage_traits.h"

#ifndef CF_KEY_PORT
#define CF_KEY_PORT catenae::port<float, 1>
#endif
#ifndef CF_INPUT_GROUP
#define CF_INPUT_GROUP 1
#endif

namespace cf {

    template <typename Port, typename Key = CF_KEY_PORT>
    class keyed_on {
      public:
        using input_port                           = Port;
        using output_port                          = Port;
        using key_port                             = Key;
        using value_type                           = typename Port::value_type;
        static constexpr std::size_t k_values      = Port::values_per_frame;
        static constexpr bool        rests_at_zero = true;

        struct state {
            float level;
        };

        using workspace = catenae::no_workspace;

        static constexpr catenae::ratio rate_ratio{1, 1};
        static constexpr std::size_t    input_group = CF_INPUT_GROUP;
        static constexpr catenae::ratio max_shortfall{0, 1};
        static constexpr catenae::ratio max_lead{0, 1};
        static constexpr std::size_t    output_quantum    = 1;
        static constexpr bool           is_in_place       = CF_INPUT_GROUP == 1;
        static constexpr bool           has_exact_latency = true;
        static constexpr catenae::ratio exact_latency{0, 1};

#ifndef CF_OMIT_RUN
        std::size_t run(state& st, workspace& ws, catenae::span<const value_type> in, catenae::span<value_type> out,
                        typename Key::input_view key) const noexcept {
            static_cast<void>(key);
            return run_held(st, ws, in, out);
        }
#endif

#ifndef CF_OMIT_RUN_HELD
        std::size_t run_held(state& st, workspace&, catenae::span<const value_type> in,
                             catenae::span<value_type> out) const noexcept {
            static_cast<void>(st);
            for (std::size_t i = 0; i < in.size(); ++i) {
                out[i] = in[i];
            }
            return in.size() / k_values;
        }
#endif

#ifdef CF_RUN_OF_FOUR
        std::size_t run(state& st, workspace& ws, catenae::span<const value_type> in,
                        catenae::span<value_type> out) const noexcept {
            return run_held(st, ws, in, out);
        }
#endif

        static constexpr std::size_t outputs_for(const state&, std::size_t n) noexcept {
            return n;
        }

        static constexpr std::size_t frames_needed(const state&, std::size_t k) noexcept {
            return k;
        }

        static constexpr std::size_t max_outputs_for(std::size_t n) noexcept {
            return n;
        }

#if CF_INPUT_GROUP > 1
        static constexpr std::size_t outputs_from_rest(std::size_t n) noexcept {
            return n;
        }
#endif

        catenae::stage_latency latency() const noexcept {
            return {0.0f, 0.0f};
        }

        std::size_t tail_frames() const noexcept {
            return 0;
        }

        std::size_t practical_tail_frames() const noexcept {
            return 0;
        }

        float flush_residue() const noexcept {
            return 0.0f;
        }
    };

    using keyed_stage = keyed_on<catenae::port<float, 1>>;

} // namespace cf


namespace catenae {

    template <typename Port, typename Key>
    struct is_stage<cf::keyed_on<Port, Key>> : std::true_type {};

} // namespace catenae


// Reading a constant of the traits instantiates them, and with them every assertion.
static_assert(catenae::stage_traits<cf::keyed_stage>::input_group >= 1, "the traits instantiate");

#endif // CATENAE_TESTS_COMPILE_FAIL_CF_KEY_H
