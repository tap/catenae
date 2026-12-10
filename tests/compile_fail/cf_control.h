/// @file cf_control.h
/// @brief A conforming stage with a control for the compile-fail battery, each part a knob.
//
// Copyright 2026 Timothy Place
//
// A case defines one or more of these before including this file, and only when
// CATENAE_CF_CONTROL is not defined, so that its control is this stage as it stands:
//
//   CF_CONTROLS       the stage's controls, in place of one control_port of unit::level
//   CF_OMIT_RUN       leaves out its run with the control's view
//   CF_OMIT_RUN_HELD  leaves out its run_held
//   CF_RUN_OF_FOUR    adds a run of four arguments
//   CF_INPUT_GROUP    its input group, in place of 1, and then not in place
//   CF_SECOND_VIEW    a second control's view after the first, in its run
//
// `controlled_on<Port>` is the stage over another port, a spectrum's among them: it copies its
// input, and `controlled` is it over one channel of float.

#ifndef CATENAE_TESTS_COMPILE_FAIL_CF_CONTROL_H
#define CATENAE_TESTS_COMPILE_FAIL_CF_CONTROL_H

#include <cstddef>
#include <type_traits>

#include "catenae/port.h"
#include "catenae/ratio.h"
#include "catenae/span.h"
#include "catenae/stage_traits.h"
#include "catenae/unit.h"

#ifndef CF_CONTROLS
#define CF_CONTROLS catenae::control_list<catenae::control_port<float, catenae::unit::level>>
#endif
#ifndef CF_INPUT_GROUP
#define CF_INPUT_GROUP 1
#endif
#ifdef CF_SECOND_VIEW
#define CF_SECOND_PARAMETER , catenae::span<const float>
#else
#define CF_SECOND_PARAMETER
#endif

namespace cf {

    template <typename Port>
    class controlled_on {
      public:
        using input_port                      = Port;
        using output_port                     = Port;
        using controls                        = CF_CONTROLS;
        using value_type                      = typename Port::value_type;
        static constexpr std::size_t k_values = Port::values_per_frame;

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

        void reset(state& st) const noexcept {
            st.level = 1.0f;
        }

#ifndef CF_OMIT_RUN
        std::size_t run(state& st, workspace& ws, catenae::span<const value_type> in, catenae::span<value_type> out,
                        catenae::span<const float> level CF_SECOND_PARAMETER) const noexcept {
            for (std::size_t i = 0; i < in.size() / k_values; ++i) {
                st.level = level[i];
                static_cast<void>(
                    run_held(st, ws, in.subspan(i * k_values, k_values), out.subspan(i * k_values, k_values)));
            }
            return in.size() / k_values;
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

    using controlled = controlled_on<catenae::port<float, 1>>;

} // namespace cf


namespace catenae {

    template <typename Port>
    struct is_stage<cf::controlled_on<Port>> : std::true_type {};

} // namespace catenae


// Reading a constant of the traits instantiates them, and with them every assertion.
static_assert(catenae::stage_traits<cf::controlled>::input_group >= 1, "the traits instantiate");

#endif // CATENAE_TESTS_COMPILE_FAIL_CF_CONTROL_H
