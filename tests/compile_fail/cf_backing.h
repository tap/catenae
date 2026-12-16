/// @file cf_backing.h
/// @brief A conforming stage and generator with a backing for the compile-fail battery, each part a knob.
//
// Copyright 2026 Timothy Place
//
// A case defines one or more of these before including this file, and only when
// CATENAE_CF_CONTROL is not defined, so that its control is this stage as it stands:
//
//   CF_RESET_OF_STATE     adds a reset(state&) beside the one that takes the backing
//   CF_RESTS_AT_ZERO      adds rests_at_zero = true
//   CF_OMIT_BACKING_SIZE  leaves out its backing_size()
//   CF_RESET_SPAN         the values its reset's span views, in place of its backing_value
//
// `backed_stage` is a mono stage of float whose state views its backing and copies its input;
// `plain_generator` is a generator that rests at zero, and declares a backing where
// CF_GENERATOR_BACKING is defined.

#ifndef CATENAE_TESTS_COMPILE_FAIL_CF_BACKING_H
#define CATENAE_TESTS_COMPILE_FAIL_CF_BACKING_H

#include <cstddef>
#include <type_traits>

#include "catenae/generator_traits.h"
#include "catenae/one_to_one.h"
#include "catenae/port.h"
#include "catenae/span.h"
#include "catenae/stage_traits.h"

#ifndef CF_RESET_SPAN
#define CF_RESET_SPAN float
#endif

namespace cf {

    class backed_stage : public catenae::one_to_one_immediate {
      public:
        using input_port                  = catenae::port<float, 1>;
        using output_port                 = catenae::port<float, 1>;
        using backing_value               = float;
        static constexpr bool is_in_place = true;
#ifdef CF_RESTS_AT_ZERO
        static constexpr bool rests_at_zero = true;
#endif

        struct state {
            float* line;
        };

        using workspace = catenae::no_workspace;

        std::size_t run(state& st, workspace&, catenae::span<const float> in, catenae::span<float> out) const noexcept {
            static_cast<void>(st);
            for (std::size_t i = 0; i < in.size(); ++i) {
                out[i] = in[i];
            }
            return in.size();
        }

        void reset(state& st, catenae::span<CF_RESET_SPAN> line) const noexcept {
            st.line = nullptr;
            static_cast<void>(line);
        }

#ifdef CF_RESET_OF_STATE
        void reset(state& st) const noexcept {
            st.line = nullptr;
        }
#endif

#ifndef CF_OMIT_BACKING_SIZE
        std::size_t backing_size() const noexcept {
            return 8;
        }
#endif
    };


    class plain_generator {
      public:
        using output_port                   = catenae::port<float, 1>;
        static constexpr bool rests_at_zero = true;
#ifdef CF_GENERATOR_BACKING
        using backing_value = float;

        std::size_t backing_size() const noexcept {
            return 8;
        }
#endif

        struct state {
            float level;
        };

        void generate(state& st, catenae::span<float> out) const noexcept {
            for (float& v : out) {
                v = st.level;
            }
        }
    };

} // namespace cf


namespace catenae {

    template <>
    struct is_stage<cf::backed_stage> : std::true_type {};

    template <>
    struct is_generator<cf::plain_generator> : std::true_type {};

} // namespace catenae

#endif // CATENAE_TESTS_COMPILE_FAIL_CF_BACKING_H
