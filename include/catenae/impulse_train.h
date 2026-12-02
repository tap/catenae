/// @file impulse_train.h
/// @brief `impulse_train`: one sample of a set amplitude every `period` frames and silence
/// between, on every channel, a generator (D55).
///
/// | Contract   |                                                                                |
/// |------------|--------------------------------------------------------------------------------|
/// | Port       | `port<S, Ch>` out, the same sample on every channel                           |
/// | Signal     | the amplitude at frames 0, period, 2 period, ... from reset, 0 elsewhere; a   |
/// |            | period of 0 is one impulse at frame 0 and silence after it, for good          |
/// | Configured | the period in frames and the amplitude, constants                             |
/// | State      | the frames until the next impulse; at rest at zero, an impulse due at once   |
/// | Use        | a click through a chain reads its latency and its impulse response; a train   |
/// |            | whose period is longer than the response reads them again every period       |
/// | Formats    | float and double; a fixed format is reached through `convert`                 |
/// | Rationale  | D55                                                                            |
///
/// @req{CAT-IMPULSE-001} From reset the amplitude is at frames 0, period, 2 period and so on,
/// on every channel, and every other sample is 0, in any chunking; a period of 1 is the
/// amplitude at every frame.
/// @req{CAT-IMPULSE-002} A period of 0 writes the amplitude at frame 0 and 0 at every frame
/// after it, however long it runs.
// Copyright 2026 Timothy Place and the catenae contributors
#ifndef CATENAE_IMPULSE_TRAIN_H
#define CATENAE_IMPULSE_TRAIN_H

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "catenae/detail/abi.h"
#include "catenae/generator_traits.h"
#include "catenae/port.h"
#include "catenae/span.h"

namespace catenae {
    inline namespace CATENAE_ABI {

        /// @brief An impulse every `period` frames on every channel of a `port<S, Ch>`.
        template <typename S, std::size_t Ch>
        class basic_impulse_train {
          public:
            using output_port = port<S, Ch>; ///< what it writes
            using value_type  = S;           ///< float or double

            static constexpr bool rests_at_zero = true; ///< an impulse is due at once

            /// When the next impulse is due.
            struct state {
                std::uint32_t wait; ///< frames until the next impulse
                std::uint32_t done; ///< 1 once a single impulse (period 0) has been written
            };

            /// An impulse of `amplitude` every `period` frames; a period of 0 is one impulse only.
            explicit constexpr basic_impulse_train(std::uint32_t period = 0, S amplitude = S{1}) noexcept
                : m_period(period)
                , m_amplitude(amplitude) {}

            /// The period in frames; 0 for a single impulse.
            constexpr std::uint32_t period() const noexcept { return m_period; }
            /// The amplitude.
            constexpr S amplitude() const noexcept { return m_amplitude; }

            /// Fills `out` with the train's next frames.
            void generate(state& st, span<S> out) const noexcept {
                const std::size_t frames = out.size() / Ch;
                for (std::size_t frame = 0; frame < frames; ++frame) {
                    S v = S{0};
                    if (st.done == 0 && st.wait == 0) {
                        v       = m_amplitude;
                        st.done = m_period == 0 ? 1u : 0u;
                        st.wait = m_period == 0 ? 0u : m_period - 1u;
                    }
                    else if (st.done == 0) {
                        --st.wait;
                    }
                    for (std::size_t c = 0; c < Ch; ++c) {
                        out[frame * Ch + c] = v;
                    }
                }
            }

          private:
            std::uint32_t m_period;    ///< frames from one impulse to the next
            S             m_amplitude; ///< the impulse's value
        };

        template <std::size_t Ch>
        using impulse_train = basic_impulse_train<float, Ch>; ///< in float (D24)
        template <std::size_t Ch>
        using impulse_train_f64 = basic_impulse_train<double, Ch>; ///< in double

        template <typename S, std::size_t Ch>
        struct is_generator<basic_impulse_train<S, Ch>> : std::bool_constant<std::is_floating_point<S>::value> {};

    } // namespace CATENAE_ABI
} // namespace catenae

#endif // CATENAE_IMPULSE_TRAIN_H
