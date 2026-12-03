/// @file impulse_train.h
/// @brief `impulse_train`: one sample of a set amplitude every `period` frames and silence
/// between, on every channel, a generator (D55).
///
/// | Contract   |                                                                                |
/// |------------|--------------------------------------------------------------------------------|
/// | Port       | `port<S, Ch>` out, the same sample on every channel                           |
/// | Signal     | the amplitude at frames 0, period, 2 period, ... from reset, 0 elsewhere; a   |
/// |            | period of 0 is one impulse at frame 0 and silence after it, for good          |
/// | Configured | an `impulse_train_design<S>`: the period in frames and the amplitude;         |
/// |            | `set_design()` between calls, which takes effect at the next impulse: it      |
/// |            | arrives when the old period put it, at the new amplitude, and the new period  |
/// |            | is counted from it; a train whose single impulse has gone is silent until it |
/// |            | is reset                                                                      |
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
/// @req{CAT-IMPULSE-003} `design()` is the period and the amplitude as configured. A design set
/// between calls takes effect at the next impulse: it arrives when the old period put it, at
/// the new amplitude, and the new period is counted from it.
// Copyright 2026 Timothy Place and the catenae contributors
#ifndef CATENAE_IMPULSE_TRAIN_H
#define CATENAE_IMPULSE_TRAIN_H

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "catenae/detail/with.h"
#include "catenae/generator_traits.h"
#include "catenae/namespace.h"
#include "catenae/port.h"
#include "catenae/span.h"

CATENAE_BEGIN_NAMESPACE

/// @brief What an impulse train is configured with: its period and its amplitude.
///
/// An aggregate, `{period, amplitude}`, a single impulse of 1 unless given, and what
/// `basic_impulse_train<S, Ch>::design()` returns and `set_design()` takes.
template <typename S>
struct impulse_train_design {
    std::uint32_t period    = 0;    ///< frames from one impulse to the next; 0 for one only
    S             amplitude = S{1}; ///< the impulse's value

    /// A copy with this `period`.
    constexpr impulse_train_design with_period(std::uint32_t value) const noexcept {
        return detail::with(*this, &impulse_train_design::period, value);
    }

    /// A copy with this `amplitude`.
    constexpr impulse_train_design with_amplitude(S value) const noexcept {
        return detail::with(*this, &impulse_train_design::amplitude, value);
    }
};

/// @brief An impulse every `period` frames on every channel of a `port<S, Ch>`.
template <typename S, std::size_t Ch>
class basic_impulse_train {
  public:
    using output_port = port<S, Ch>;             ///< what it writes
    using value_type  = S;                       ///< float or double
    using design_type = impulse_train_design<S>; ///< what it is configured with

    static constexpr bool rests_at_zero = true; ///< an impulse is due at once

    /// When the next impulse is due.
    struct state {
        std::uint32_t wait; ///< frames until the next impulse
        std::uint32_t done; ///< 1 once a single impulse (period 0) has been written
    };

    /// An impulse of `amplitude` every `period` frames; a period of 0 is one impulse only.
    explicit constexpr basic_impulse_train(std::uint32_t period = 0, S amplitude = S{1}) noexcept
        : m_design{period, amplitude} {}
    /// A train of a design's period and amplitude.
    explicit constexpr basic_impulse_train(const design_type& design) noexcept
        : m_design(design) {}

    /// The period and the amplitude, as configured.
    constexpr const design_type& design() const noexcept { return m_design; }
    /// A new design, between calls.
    constexpr void set_design(const design_type& design) noexcept { m_design = design; }
    /// The period in frames; 0 for a single impulse.
    constexpr std::uint32_t period() const noexcept { return m_design.period; }
    /// The amplitude.
    constexpr S amplitude() const noexcept { return m_design.amplitude; }

    /// Fills `out` with the train's next frames.
    void generate(state& st, span<S> out) const noexcept {
        const std::size_t frames = out.size() / Ch;
        for (std::size_t frame = 0; frame < frames; ++frame) {
            S v = S{0};
            if (st.done == 0 && st.wait == 0) {
                v       = m_design.amplitude;
                st.done = m_design.period == 0 ? 1u : 0u;
                st.wait = m_design.period == 0 ? 0u : m_design.period - 1u;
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
    design_type m_design; ///< the period and the amplitude
};

template <std::size_t Ch>
using impulse_train = basic_impulse_train<float, Ch>; ///< in float (D24)
template <std::size_t Ch>
using impulse_train_f64 = basic_impulse_train<double, Ch>; ///< in double

template <typename S, std::size_t Ch>
struct is_generator<basic_impulse_train<S, Ch>> : std::bool_constant<std::is_floating_point<S>::value> {};

CATENAE_END_NAMESPACE

#endif // CATENAE_IMPULSE_TRAIN_H
