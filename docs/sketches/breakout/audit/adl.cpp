// The lead's check of the audit's finding on `|`: two stages of another namespace, neither derived
// from a class of catenae's, joined with `|`. The stage is the immediate frame-by-frame form written
// out, member by member. With -DUSING the namespace brings catenae's operator.
//
// Copyright 2026 Timothy Place

#include "catenae/stage.h"

namespace outside {
#ifdef USING
    using catenae::operator|;
#endif

    template <std::size_t Ch>
    struct pass {
        using input_port  = catenae::port<float, Ch>;
        using output_port = catenae::port<float, Ch>;
        struct state {};
        using workspace = catenae::no_workspace;

        static constexpr bool           is_in_place       = true;
        static constexpr bool           rests_at_zero     = true;
        static constexpr catenae::ratio rate_ratio{1, 1};
        static constexpr std::size_t    input_group = 1;
        static constexpr catenae::ratio max_shortfall{0, 1};
        static constexpr catenae::ratio max_lead{0, 1};
        static constexpr std::size_t    output_quantum    = 1;
        static constexpr bool           has_exact_latency = true;
        static constexpr catenae::ratio exact_latency{0, 1};

        static constexpr std::size_t outputs_for(const state&, std::size_t n) noexcept {
            return n;
        }

        static constexpr std::size_t frames_needed(const state&, std::size_t k) noexcept {
            return k;
        }

        static constexpr std::size_t max_outputs_for(std::size_t n) noexcept {
            return n;
        }

        static constexpr catenae::stage_latency latency() noexcept {
            return {0.0f, 0.0f};
        }

        static constexpr std::size_t tail_frames() noexcept {
            return 0;
        }

        static constexpr std::size_t practical_tail_frames() noexcept {
            return 0;
        }

        static constexpr float flush_residue() noexcept {
            return 0.0f;
        }

        std::size_t run(state&, workspace&, catenae::span<const float> in, catenae::span<float> out) const noexcept {
            for (std::size_t i = 0; i < in.size(); ++i) {
                out[i] = in[i];
            }
            return in.size() / Ch;
        }
    };
} // namespace outside

namespace catenae {
    template <std::size_t Ch>
    struct is_stage<outside::pass<Ch>> : std::true_type {};
} // namespace catenae

static_assert(sizeof(catenae::stage_traits<outside::pass<2>>) > 0, "the stage written out meets the stage contract");

auto join(const outside::pass<2>& a, const outside::pass<2>& b) {
    return a | b;
}
