/// @file settle.h
/// @brief `settle`: the outside library's recursive stage, each frame half the way to its input.
//
// Copyright 2026 Timothy Place
//
// What a library built on catenae needs and finds public to write a recursion: beside the stage's
// contract, the audit level's check that the thread flushes subnormals as the build states, inside
// a test of the level, since the check's condition reads the control register and a boundary build
// evaluates it too.

#ifndef CATENAE_TESTS_CONSUMER_INCLUDE_OUTSIDE_SETTLE_H
#define CATENAE_TESTS_CONSUMER_INCLUDE_OUTSIDE_SETTLE_H

#include "catenae/stage.h"
#include "outside/names.h"
#include "outside/namespace.h"

OUTSIDE_BEGIN_NAMESPACE


/// y[n] = (x[n] + y[n - 1]) / 2, on every channel.
template <std::size_t Ch>
class settle : public catenae::one_to_one {
    static_assert(Ch >= 1, "outside: settle takes one channel or more");

  public:
    using input_port  = catenae::port<float, Ch>;
    using output_port = catenae::port<float, Ch>;
    using workspace   = catenae::no_workspace;

    static constexpr bool           is_in_place       = true;
    static constexpr bool           rests_at_zero     = true;
    static constexpr bool           has_exact_latency = false;
    static constexpr catenae::ratio exact_latency{0, 1};

    /// Each channel's last output.
    struct state {
        std::array<float, Ch> last;
    };

    /// Nominal, the group delay at DC, 1 frame; its deviation to Nyquist's, -1/3 of one.
    static constexpr catenae::stage_latency latency() noexcept {
        return {1.0f, 4.0f / 3.0f};
    }

    /// An output within full scale halves to zero: 2^-149 is the last value a float holds, and half
    /// of it rounds to zero.
    static constexpr std::size_t tail_frames() noexcept {
        return 150;
    }

    /// 2^-20 is under -120 dB.
    static constexpr std::size_t practical_tail_frames() noexcept {
        return 20;
    }

    /// Silent past its tail.
    static constexpr float flush_residue() noexcept {
        return 0.0f;
    }

    std::size_t run(state& st, workspace&, catenae::span<const float> in, catenae::span<float> out) const noexcept {
        if constexpr (CATENAE_CHECKS == CATENAE_CHECKS_AUDIT) {
            catenae::check_audit(catenae::flush_to_zero_as_stated<float>(), catenae::check::flush_to_zero);
        }
        for (std::size_t i = 0; i < in.size(); ++i) {
            float& y = st.last[i % Ch];
            y        = 0.5f * (in[i] + y);
            out[i]   = y;
        }
        return in.size() / Ch;
    }
};


OUTSIDE_END_NAMESPACE


namespace catenae {

    template <std::size_t Ch>
    struct is_stage<outside::settle<Ch>> : std::true_type {};

} // namespace catenae

#endif // CATENAE_TESTS_CONSUMER_INCLUDE_OUTSIDE_SETTLE_H
