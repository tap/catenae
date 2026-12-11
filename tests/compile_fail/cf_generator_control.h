/// @file cf_generator_control.h
/// @brief A conforming generator with a control for the compile-fail battery, each part a knob.
//
// Copyright 2026 Timothy Place
//
// A case defines one or more of these before including this file, and only when
// CATENAE_CF_CONTROL is not defined, so that its control is this generator as it stands:
//
//   CF_CONTROLS             its controls, in place of one control_port of unit::level
//   CF_OMIT_GENERATE        leaves out its generate with the control's view
//   CF_OMIT_GENERATE_HELD   leaves out its generate_held
//   CF_GENERATE_OF_TWO      adds a generate of two arguments, not noexcept
//   CF_SECOND_VIEW          a second control's view after the first, in its generate

#ifndef CATENAE_TESTS_COMPILE_FAIL_CF_GENERATOR_CONTROL_H
#define CATENAE_TESTS_COMPILE_FAIL_CF_GENERATOR_CONTROL_H

#include <cstddef>
#include <type_traits>

#include "catenae/generator_traits.h"
#include "catenae/port.h"
#include "catenae/span.h"
#include "catenae/unit.h"

#ifndef CF_CONTROLS
#define CF_CONTROLS catenae::control_list<catenae::control_port<float, catenae::unit::level>>
#endif
#ifdef CF_SECOND_VIEW
#define CF_SECOND_PARAMETER , catenae::span<const float>
#else
#define CF_SECOND_PARAMETER
#endif

namespace cf {

    class controlled_generator {
      public:
        using output_port = catenae::port<float, 1>;
        using controls    = CF_CONTROLS;

        struct state {
            float level;
        };

        void reset(state& st) const noexcept {
            st.level = 1.0f;
        }

#ifndef CF_OMIT_GENERATE
        void generate(state& st, catenae::span<float> out,
                      catenae::span<const float> level CF_SECOND_PARAMETER) const noexcept {
            for (std::size_t i = 0; i < out.size(); ++i) {
                st.level = level[i];
                out[i]   = st.level;
            }
        }
#endif

#ifndef CF_OMIT_GENERATE_HELD
        void generate_held(state& st, catenae::span<float> out) const noexcept {
            for (float& v : out) {
                v = st.level;
            }
        }
#endif

#ifdef CF_GENERATE_OF_TWO
        void generate(state& st, catenae::span<float> out) const {
            for (float& v : out) {
                v = st.level;
            }
        }
#endif
    };

} // namespace cf


namespace catenae {

    template <>
    struct is_generator<cf::controlled_generator> : std::true_type {};

} // namespace catenae


// Reading a constant of the traits instantiates them, and with them every assertion.
static_assert(catenae::generator_traits<cf::controlled_generator>::opted_in, "the traits instantiate");

#endif // CATENAE_TESTS_COMPILE_FAIL_CF_GENERATOR_CONTROL_H
