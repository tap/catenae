/// @file half_wave_decorrelator.h
/// @brief `half_wave_decorrelator`: Benesty, Morgan and Sondhi's half-wave nonlinearity, which
/// lets a canceller of several references tell their paths apart.
///
/// Two loudspeakers fed from one talker through two rooms play signals so alike that a canceller
/// fed both cannot find each path, only one of many filters that cancel the echo while the far
/// room stays as it is. Benesty, Morgan and Sondhi add to each feed a small nonlinear part of its
/// own, the positive half-wave on one and the negative on the other, x + a (x + |x|) / 2 and
/// x + a (x - |x|) / 2, which no linear filter of the far room makes alike, so the paths become
/// unique (IEEE Trans. Speech Audio Process. 6(2), 1998). `half_wave_decorrelator<S, Ch>` adds the
/// positive half-wave on its even channels and the negative on its odd, each sample the formula's
/// expression with a / 2 formed once: a pair is the paper's. The factor a is its design's, set
/// between calls and taken at the next frame, with no ramp. The added part is not zero on average,
/// a / 2 of the mean of x + |x| on an even channel and of x - |x| on an odd. Whether it is audible
/// is a measurement: the battery's masking model, Johnston's, gives the figures on the card.
///
/// | Contract   |                                                                                  |
/// |------------|----------------------------------------------------------------------------------|
/// | Ports      | `port<S, Ch>` in and out                                                         |
/// | Ratio      | 1:1, in place, input group 1                                                     |
/// | Configured | a `half_wave_decorrelator_design<S>`: the factor a; `set_design()` between calls |
/// | Even ch.   | x + h (x + abs(x)), h = a / 2, each operation rounded once in S                  |
/// | Odd ch.    | x + h (x - abs(x)), the same h                                                   |
/// | State      | none (`rests_at_zero`)                                                           |
/// | Workspace  | none                                                                             |
/// | Latency    | exactly 0                                                                        |
/// | Tail       | 0 frames                                                                         |
/// | Formats    | float and double                                                                 |
/// | Limits     | the added part's mean; its audibility by Johnston's model; infinity's sign       |
///
/// Its requirements, @reqref{CAT-HALF-WAVE-DECORRELATOR-001} to
/// @reqref{CAT-HALF-WAVE-DECORRELATOR-005}, are in `requirements/half_wave_decorrelator.sdoc`, its
/// limits @reqref{CAT-HALF-WAVE-DECORRELATOR-004} and @reqref{CAT-HALF-WAVE-DECORRELATOR-005}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_HALF_WAVE_DECORRELATOR_H
#define CATENAE_HALF_WAVE_DECORRELATOR_H

#include <cmath>

#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


/// What a half-wave decorrelator is configured with: the factor a of the half-wave it adds, 0 for
/// none; the battery measures 0.1 to 0.5. An aggregate, `{a}`, and what
/// `half_wave_decorrelator<S, Ch>::design()` returns and `set_design()` takes.
template <typename S>
struct half_wave_decorrelator_design {
    S a; ///< the half-wave's factor

    /// A copy with this `a`.
    constexpr half_wave_decorrelator_design with_a(S v) const noexcept {
        return with(*this, &half_wave_decorrelator_design::a, v);
    }
};


/// The half-wave nonlinearity over a `port<S, Ch>`: the positive half-wave added on each even
/// channel, the negative on each odd.
template <typename S, std::size_t Ch>
class half_wave_decorrelator : public one_to_one_immediate {
    static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value,
                  "catenae: half_wave_decorrelator takes float or double");

  public:
    using input_port  = port<S, Ch>;                      ///< what it reads
    using output_port = port<S, Ch>;                      ///< what it writes
    using design_type = half_wave_decorrelator_design<S>; ///< what it is configured with

    static constexpr bool is_in_place   = true;
    static constexpr bool rests_at_zero = true; ///< it remembers nothing

    /// Nothing.
    struct state {};

    using workspace = no_workspace; ///< nothing

    /// A decorrelator of factor `a`.
    explicit constexpr half_wave_decorrelator(S a) noexcept
    : m_design{a} {}

    /// A decorrelator of a design's factor.
    explicit constexpr half_wave_decorrelator(const design_type& design) noexcept
    : m_design(design) {}

    /// The factor, as configured.
    constexpr const design_type& design() const noexcept {
        return m_design;
    }

    /// A new factor, taken from the next run(). Between calls only.
    constexpr void set_design(const design_type& design) noexcept {
        m_design = design;
    }

    /// Each sample and its channel's half-wave.
    std::size_t run(state&, workspace&, span<const S> in, span<S> out) const noexcept {
        const S h = m_design.a * S(0.5);
        for (std::size_t i = 0; i < in.size(); ++i) {
            out[i] = (i % Ch) % 2 == 0 ? positive(in[i], h) : negative(in[i], h);
        }
        return in.size() / Ch;
    }

    /// x and its positive half-wave by h: x + h (x + |x|), |x| its sign bit cleared.
    static S positive(S x, S h) noexcept {
        return x + h * (x + std::fabs(x));
    }

    /// x and its negative half-wave by h: x + h (x - |x|).
    static S negative(S x, S h) noexcept {
        return x + h * (x - std::fabs(x));
    }

  private:
    design_type m_design;
};


template <typename S, std::size_t Ch>
struct is_stage<half_wave_decorrelator<S, Ch>> : std::true_type {};


CATENAE_END_NAMESPACE

#endif // CATENAE_HALF_WAVE_DECORRELATOR_H
