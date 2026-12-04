// Copyright 2026 Timothy Place
//
// An inject over a generator whose port is planar: an inject adds into interleaved audio.
// @relation(CAT-INJECT-003, scope=line)
// Expect: catenae: an inject adds into interleaved audio

#include <array>
#include <cstddef>
#include <type_traits>

#include "catenae/inject.h"

namespace cf {

#ifdef CATENAE_CF_CONTROL
    constexpr catenae::layout k_layout = catenae::layout::interleaved;
#else
    constexpr catenae::layout k_layout = catenae::layout::planar;
#endif
    class silence {
      public:
        using output_port                   = catenae::port<float, 2, k_layout>;
        static constexpr bool rests_at_zero = true;

        struct state {
            std::size_t frames;
        };

        void generate(state& st, catenae::span<float> out) const noexcept {
            for (float& v : out) {
                v = 0.0f;
            }
            st.frames += out.size() / 2;
        }

        void generate(state& st, std::array<catenae::span<float>, 2> out) const noexcept {
            for (float& v : out[0]) {
                v = 0.0f;
            }
            for (float& v : out[1]) {
                v = 0.0f;
            }
            st.frames += out[0].size();
        }
    };

} // namespace cf


namespace catenae {

    template <>
    struct is_generator<cf::silence> : std::true_type {};

} // namespace catenae


namespace cf {

    using inject_t = catenae::inject<2, silence>;

} // namespace cf


static_assert(catenae::stage_traits<cf::inject_t>::opted_in, "a stage");
