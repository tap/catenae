/// @file key.cpp
/// @brief The C ABI's section for notebooks/key.ipynb: examples/ring_modulator.h's stage, written
/// outside the library, whose key multiplies its input, in the example's chain behind the low-pass
/// and alone; and the key's delay.
//
// Copyright 2026 Timothy Place

#include <cstddef>

#include "catenae_c_definitions.h"
#include "ring_modulator.h"

namespace catenae_c_types {

    /// The example's input: band-limited by the low-pass, then times the key, one value a frame.
    struct modulated {
        using type      = example::modulated_t;
        using key_stage = example::ring_t;

        static type shipped() noexcept {
            return example::modulated;
        }

        static std::size_t call(const type& c, catenae::state_of<type>& st, catenae::workspace_of<type>& ws,
                                catenae::span<const float> in, catenae::span<float> out, const float* key,
                                std::size_t key_values) noexcept {
            return c.process(st, ws, in, out,
                             catenae::key<example::ring_t>(catenae::span<const float>(key, key_values)));
        }
    };

    /// The ring modulator alone, with no low-pass ahead of it: what folds back past Nyquist.
    struct modulator_alone {
        using type      = decltype(catenae::chain(example::ring_t{}));
        using key_stage = example::ring_t;

        static type shipped() noexcept {
            return catenae::chain(example::ring_t{});
        }

        static std::size_t call(const type& c, catenae::state_of<type>& st, catenae::workspace_of<type>& ws,
                                catenae::span<const float> in, catenae::span<float> out, const float* key,
                                std::size_t key_values) noexcept {
            return c.process(st, ws, in, out,
                             catenae::key<example::ring_t>(catenae::span<const float>(key, key_values)));
        }
    };

    /// The key's chain: a delay of the low-pass's 31 frames.
    struct key_delayed {
        using type = example::key_path_t;

        static type shipped() noexcept {
            return example::key_path;
        }
    };

} // namespace catenae_c_types


CATENAE_C_DEFINE_SECTION(CATENAE_C_KEY)
