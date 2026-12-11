/// @file phasor.h
/// @brief `phasor`: a phase as a signal, the sync source of a synced oscillator; a generator.
///
/// `phasor<S, Control>` writes the phase of a 32-bit accumulator in half-cycles on [-1, 1), one
/// channel of `unit::phase`: frame n is the phase after frame n's increment, the phase the frame
/// ends at, so an oscillator synced to it restarts in the frame where it wraps. Its design
/// (`phasor_design`, one type for every format) holds a frequency in cycles per sample, taken as
/// an oscillator's is, and the phase a reset starts at. With `phasor_control::frequency` it takes
/// a control of `unit::frequency`, a fraction of Nyquist, and each frame's increment is that
/// control's, converted as an oscillator converts it: a phasor and an oscillator given one
/// frequency control make the same increments, in integers, and stay together for ever. A
/// controlled phasor rests where that conversion of the design's frequency puts it,
/// `rest_frequency()`. In `double` the word is exact; in `float` it is the word's top 24 bits, so
/// that it is never 1, in steps of 256 words.
///
/// | Contract   |                                                                              |
/// |------------|------------------------------------------------------------------------------|
/// | Ports      | `control_port_for<S, unit::phase>` out; a control of `unit::frequency` by `Control` |
/// | Configured | a `phasor_design`; `set_design()` between calls keeps the running phase      |
/// | State      | the phase, the last increment, and a first-frame flag                        |
/// | Latency    | none: frame n is the phase after frame n's increment                         |
/// | Output     | the word times 2^-31; in `float` its top 24 bits, so never 1                 |
/// | Controls   | frequency on [-1, 1], clamped, 0 for not a number                            |
/// | Formats    | float and double                                                             |
///
/// Its requirements are @reqref{CAT-PHASOR-001} to @reqref{CAT-PHASOR-006}, in
/// `requirements/phasor.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_PHASOR_H
#define CATENAE_PHASOR_H

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "catenae/detail/oscillator_kernel.h"
#include "catenae/generator_traits.h"
#include "catenae/namespace.h"
#include "catenae/port.h"
#include "catenae/span.h"
#include "catenae/tone.h"
#include "catenae/unit.h"
#include "catenae/with.h"

CATENAE_BEGIN_NAMESPACE


/// Which control a phasor takes: none, or a frequency.
enum class phasor_control : std::uint8_t { none, frequency };


/// What a phasor is configured with, in every format. An aggregate, of frequency 0 and phase 0
/// unless given, and what `phasor<S, ...>::design()` returns.
struct phasor_design {
    double frequency = 0.0; ///< cycles per sample, signed, taken modulo 1 as an oscillator's is
    double phase     = 0.0; ///< cycles: where a reset starts

    /// A copy with this `frequency`.
    constexpr phasor_design with_frequency(double value) const noexcept {
        return with(*this, &phasor_design::frequency, value);
    }

    /// A copy with this `phase`.
    constexpr phasor_design with_phase(double value) const noexcept {
        return with(*this, &phasor_design::phase, value);
    }
};


namespace detail {

    /// A phasor's `controls`; the free one has no such member.
    template <typename S, phasor_control Control>
    struct phasor_controls {};

    template <typename S>
    struct phasor_controls<S, phasor_control::frequency> {
        using controls = control_list<control_port_for<S, unit::frequency>>; ///< the frequency
    };

} // namespace detail


/// A phase as a signal: one channel of `unit::phase`, frame n the phase after its increment.
template <typename S, phasor_control Control = phasor_control::none>
class phasor : public detail::phasor_controls<S, Control> {
    static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value,
                  "catenae: a phasor is float or double");
    static_assert(Control == phasor_control::none || Control == phasor_control::frequency,
                  "catenae: a phasor's control is phasor_control::none or phasor_control::frequency");

    static constexpr bool k_frequency = Control == phasor_control::frequency;

  public:
    using output_port = control_port_for<S, unit::phase>; ///< what it writes
    using value_type  = S;                                ///< float or double
    using design_type = phasor_design;                    ///< what it is configured with

    /// Where it is: the phase, the last frame's increment, and whether no frame has run since a
    /// reset.
    struct state {
        std::uint32_t phase;     ///< 2^32 to a cycle
        std::int32_t  increment; ///< the last frame's
        std::uint32_t fresh;     ///< 1 from a reset until a frame has run
    };

    /// A phasor of a design.
    explicit constexpr phasor(const design_type& design) noexcept
    : m_word(detail::tone_phase(design.frequency))
    , m_increment(k_frequency ? detail::oscillator_rest<S>(static_cast<std::int32_t>(m_word))
                              : static_cast<std::int32_t>(m_word))
    , m_start(detail::tone_phase(design.phase)) {}

    /// A phasor of `frequency` cycles per sample, starting at `phase` cycles.
    explicit constexpr phasor(double frequency, double phase = 0.0) noexcept
    : phasor(design_type{frequency, phase}) {}

    /// The design as realised: its frequency and phase multiples of 2^-32 below 1.
    constexpr design_type design() const noexcept {
        return {static_cast<double>(m_word) / detail::k_oscillator_cycle,
                static_cast<double>(m_start) / detail::k_oscillator_cycle};
    }

    /// A new design, between calls: a free phasor's frequency from the next frame, the running
    /// phase carrying on.
    constexpr void set_design(const design_type& design) noexcept {
        *this = phasor(design);
    }

    /// The increment the design's frequency is realised as, a signed word; with a frequency
    /// control, where that control rests.
    constexpr std::int32_t increment() const noexcept {
        return m_increment;
    }

    /// Where a frequency control rests: the value whose conversion is `increment()`, exactly.
    constexpr S rest_frequency() const noexcept {
        return detail::oscillator_control_of<S>(m_increment);
    }

    /// At the design's phase, and no frame run.
    void reset(state& st) const noexcept {
        st.phase     = m_start;
        st.increment = m_increment;
        st.fresh     = 1;
    }

    /// Fills `out` with the next frames' phases: the free phasor.
    template <phasor_control C = Control, std::enable_if_t<C == phasor_control::none, int> = 0>
    void generate(state& st, span<S> out) const noexcept {
        run(st, out, nullptr);
    }

    /// With a frequency control.
    template <phasor_control C = Control, std::enable_if_t<C == phasor_control::frequency, int> = 0>
    void generate(state& st, span<S> out, span<const S> frequency) const noexcept {
        run(st, out, frequency.data());
    }

    /// The frequency held: the last frame's increment, or before any frame the design's rest.
    template <phasor_control C = Control, std::enable_if_t<C == phasor_control::frequency, int> = 0>
    void generate_held(state& st, span<S> out) const noexcept {
        run(st, out, nullptr);
    }

  private:
    /// A phase word as the control's value: in `float` its top 24 bits, which the format holds.
    static S as_control(std::uint32_t u) noexcept {
        constexpr std::uint32_t kept = std::is_same<S, float>::value ? 0xFFFFFF00u : 0xFFFFFFFFu;
        return static_cast<S>(static_cast<std::int32_t>(u & kept)) * static_cast<S>(1.0 / 2147483648.0);
    }

    void run(state& st, span<S> out, const S* fc) const noexcept {
        std::uint32_t u   = st.phase;
        std::int32_t  inc = k_frequency && st.fresh == 0u ? st.increment : m_increment;
        for (std::size_t n = 0; n < out.size(); ++n) {
            if constexpr (k_frequency) {
                if (fc != nullptr) {
                    inc = detail::oscillator_increment(fc[n]);
                }
            }
            u += static_cast<std::uint32_t>(inc);
            out[n] = as_control(u);
        }
        st.phase     = u;
        st.increment = inc;
        st.fresh     = out.size() != 0 ? 0u : st.fresh;
    }

    std::uint32_t m_word;      ///< the design's frequency as a word
    std::int32_t  m_increment; ///< the free increment, or the frequency control's rest
    std::uint32_t m_start;     ///< the phase a reset starts at
};


template <typename S, phasor_control Control>
struct is_generator<phasor<S, Control>> : std::true_type {};


CATENAE_END_NAMESPACE

#endif // CATENAE_PHASOR_H
