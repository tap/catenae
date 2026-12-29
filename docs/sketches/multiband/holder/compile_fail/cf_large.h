// Copyright 2026 Timothy Place

/// @file cf_large.h
/// @brief A stage of exactly `Bytes` bytes, for the size's edge.
///
/// Throwaway (docs/sketches/multiband).

#ifndef SKETCH_HOLDER_CF_LARGE_H
#define SKETCH_HOLDER_CF_LARGE_H

#include "catenae/stage.h"

namespace cf_large {

    template <std::size_t Bytes>
    class table : public catenae::one_to_one_immediate {
      public:
        using input_port                    = catenae::port<float, 1>;
        using output_port                   = catenae::port<float, 1>;
        static constexpr bool is_in_place   = true;
        static constexpr bool rests_at_zero = true;

        struct state {};

        using workspace = catenae::no_workspace;

        std::size_t run(state&, workspace&, catenae::span<const float> in, catenae::span<float> out) const noexcept {
            for (std::size_t f = 0; f < in.size(); ++f) {
                out[f] = in[f] * m_values[f % m_values.size()];
            }
            return in.size();
        }

      private:
        std::array<float, Bytes / sizeof(float)> m_values{};
    };

} // namespace cf_large

namespace catenae {

    template <std::size_t Bytes>
    struct is_stage<cf_large::table<Bytes>> : std::true_type {};

} // namespace catenae

#endif // SKETCH_HOLDER_CF_LARGE_H
