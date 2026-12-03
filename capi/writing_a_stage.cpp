/// @file writing_a_stage.cpp
/// @brief The C ABI's section for notebooks/writing_a_stage.ipynb: examples/difference.h's stage,
/// written outside the library, in examples/writing_a_stage.cpp's chain.
// Copyright 2026 Timothy Place and the catenae contributors
#include <type_traits>

#include "catenae/chain.h"
#include "catenae/gain.h"
#include "catenae_c_definitions.h"
#include "difference.h"

namespace catenae_c_types {

    /// The first difference, then half: the example's chain.
    struct difference_chain {
        static constexpr auto make_chain() noexcept {
            return catenae::chain(example::difference<2>{}) | catenae::gain<float, 2>{0.5f, 0};
        }
        using type =
            std::remove_cv_t<decltype(catenae::chain(example::difference<2>{}) | catenae::gain<float, 2>{0.5f, 0})>;
        static type shipped() noexcept { return make_chain(); }
    };

} // namespace catenae_c_types

CATENAE_C_DEFINE_SECTION(CATENAE_C_WRITING_A_STAGE)
