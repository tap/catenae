/// @file offset.h
/// @brief `offset`: a value added to every sample, saturating in fixed point.
///
/// `offset<S, Ch>` adds its design's value to every sample of every channel, so a chain that makes
/// a control sets its centre: `emit(tone) | gain | offset | octaves_to_frequency` swings a tone's
/// depth about the offset's octave. A design set between calls takes effect at the next frame, all
/// at once: it has no ramp, and an offset of an audio signal steps where it changes. In fixed point
/// the value is in the samples' own format and the sum saturates at the format's limits, so a sum
/// past them holds there and never wraps. In `float` and `double` the sum is the type's own.
///
/// | Contract   |                                                                                  |
/// |------------|----------------------------------------------------------------------------------|
/// | Ports      | `port<S, Ch>` in and out                                                         |
/// | Ratio      | 1:1, in place, input group 1                                                     |
/// | Configured | an `offset_design<S>`: the value, in S; `set_design()` between calls             |
/// | Sum        | x + v, rounded once in float and double; exact and saturated in fixed point      |
/// | State      | none (`rests_at_zero`)                                                           |
/// | Workspace  | none                                                                             |
/// | Latency    | exactly 0                                                                        |
/// | Tail       | 0 frames                                                                         |
/// | Formats    | float, double, q15, q31, Q4.27 and Q7.24                                         |
/// | Limits     | a change of value steps at once; a sum past a fixed format's limits holds at one |
///
/// Its requirements, @reqref{CAT-OFFSET-001} to @reqref{CAT-OFFSET-004}, are in
/// `requirements/offset.sdoc`, its limit @reqref{CAT-OFFSET-004}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_OFFSET_H
#define CATENAE_OFFSET_H

#include "catenae/detail/with.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


/// What an offset is configured with: the value it adds, in the samples' own format. An aggregate,
/// `{value}`, and what `offset<S, Ch>::design()` returns and `set_design()` takes.
template <typename S>
struct offset_design {
    using value_type = storage_t<S>; ///< the sample's type, or its fixed format's storage

    value_type value; ///< what every sample has added to it

    /// A copy with this `value`.
    constexpr offset_design with_value(value_type v) const noexcept {
        return detail::with(*this, &offset_design::value, v);
    }
};


/// A value added to every channel of a `port<S, Ch>`.
template <typename S, std::size_t Ch>
class offset : public one_to_one_immediate {
    static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value || std::is_same<S, q15>::value
                      || std::is_same<S, q31>::value || std::is_same<S, q4_27>::value || std::is_same<S, q7_24>::value,
                  "catenae: offset takes float, double, q15, q31, q4_27 or q7_24");

  public:
    using input_port  = port<S, Ch>;                      ///< what it reads
    using output_port = port<S, Ch>;                      ///< what it writes
    using design_type = offset_design<S>;                 ///< what it is configured with
    using value_type  = typename design_type::value_type; ///< what a sample and the value are

    static constexpr bool is_in_place   = true;
    static constexpr bool rests_at_zero = true; ///< it remembers nothing

    /// Nothing.
    struct state {};

    using workspace = no_workspace; ///< nothing

    /// An offset of `value`.
    explicit constexpr offset(value_type value) noexcept
    : m_design{value} {}

    /// An offset of a design's value.
    explicit constexpr offset(const design_type& design) noexcept
    : m_design(design) {}

    /// The value, as configured.
    constexpr const design_type& design() const noexcept {
        return m_design;
    }

    /// A new value, added from the next run(). Between calls only.
    constexpr void set_design(const design_type& design) noexcept {
        m_design = design;
    }

    /// Every sample plus the value.
    std::size_t run(state&, workspace&, span<const value_type> in, span<value_type> out) const noexcept {
        const value_type v = m_design.value;
        for (std::size_t i = 0; i < in.size(); ++i) {
            out[i] = sum(in[i], v);
        }
        return in.size() / Ch;
    }

    /// One sample plus a value, by the contract above.
    static constexpr value_type sum(value_type x, value_type v) noexcept {
        if constexpr (format_traits<S>::is_fixed_point) {
            return clamp_sat<value_type>(static_cast<std::int64_t>(x) + v);
        }
        else {
            return x + v;
        }
    }

  private:
    design_type m_design;
};


template <typename S, std::size_t Ch>
struct is_stage<offset<S, Ch>> : std::true_type {};


CATENAE_END_NAMESPACE

#endif // CATENAE_OFFSET_H
