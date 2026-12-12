/// @file writing_a_controlled_stage.cpp
/// @brief The C ABI's section for notebooks/writing_a_controlled_stage.ipynb: examples/amplifier.h's
/// stage, written outside the library, whose level is a control, in examples/tremolo.h's chain, and
/// the chain that makes its level.
//
// Copyright 2026 Timothy Place

#include <cstddef>
#include <type_traits>

#include "catenae_c_definitions.h"
#include "tremolo.h"

namespace catenae_c_types {

    /// The example's level: a tone of 4 Hz, half of full scale, raised by a half.
    struct depth {
        using type = std::remove_const_t<decltype(example::depth)>;

        static type shipped() noexcept {
            return example::depth;
        }
    };

    /// The example's tremolo: a gain of 1/2, then the amplifier, its level a value a frame.
    struct tremolo {
        using type = std::remove_const_t<decltype(example::tremolo)>;

        static type shipped() noexcept {
            return example::tremolo;
        }

        static std::size_t call(const type& c, catenae::state_of<type>& st, catenae::workspace_of<type>& ws,
                                catenae::span<const float> in, catenae::span<float> out, const float* level,
                                std::size_t level_values) noexcept {
            return c.process(st, ws, in, out,
                             catenae::control<example::amplifier<2>, catenae::unit::level>(
                                 catenae::span<const float>(level, level_values)));
        }
    };

} // namespace catenae_c_types


CATENAE_C_DEFINE_SECTION(CATENAE_C_WRITING_A_CONTROLLED_STAGE)
