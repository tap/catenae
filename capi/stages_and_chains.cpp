/// @file stages_and_chains.cpp
/// @brief The C ABI's section for notebooks/stages_and_chains.ipynb: examples/channel_strip.h's strip.
//
// Copyright 2026 Timothy Place

#include "catenae_c_definitions.h"
#include "channel_strip.h"

namespace catenae_c_types {

    /// The guide's strip: a gain whose level ramps over 96 frames, a 32-frame delay, a halving.
    struct strip {
        using type = std::remove_const_t<example::channel_strip_t>; // a copy whose level it sets

        static type shipped() noexcept {
            return example::channel_strip;
        }

        static void set_level(type& c, float level) noexcept {
            c.stage<0>().set_design(c.stage<0>().design().with_level(level));
        }
    };

} // namespace catenae_c_types


CATENAE_C_DEFINE_SECTION(CATENAE_C_STAGES_AND_CHAINS)
