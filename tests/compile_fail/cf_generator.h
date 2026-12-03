/// @file cf_generator.h
/// @brief A conforming generator for the compile-fail battery, each member a knob a case may turn.
// Copyright 2026 Timothy Place and the catenae contributors
//
//   CF_OMIT_<MEMBER>  REST, GENERATE
//   CF_MEMBERS        members, after the rest
#ifndef CATENAE_TESTS_COMPILE_FAIL_CF_GENERATOR_H
#define CATENAE_TESTS_COMPILE_FAIL_CF_GENERATOR_H

#include <cstddef>
#include <cstdint>

#include "catenae/generator_traits.h"
#include "catenae/port.h"
#include "catenae/span.h"

#ifndef CF_MEMBERS
#define CF_MEMBERS
#endif

namespace cf {

    class generator {
      public:
        using output_port = catenae::port<float, 1>;
#ifndef CF_OMIT_REST
        static constexpr bool rests_at_zero = true;
#endif
        struct state {
            std::uint32_t frames;
        };
#ifndef CF_OMIT_GENERATE
        void generate(state& st, catenae::span<float> out) const noexcept {
            for (float& v : out) {
                v = static_cast<float>(st.frames++ % 8u);
            }
        }
#endif
        CF_MEMBERS
    };

} // namespace cf

static_assert(!catenae::generator_traits<cf::generator>::opted_in, "the traits instantiate");

#endif // CATENAE_TESTS_COMPILE_FAIL_CF_GENERATOR_H
