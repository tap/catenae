/// @file toggled.h
/// A sketch for choice G of the amendment's audit: a stage whose `run` depends on a template
/// argument, in the form D61 gives a controlled `svf` (one template, a value parameter whose
/// default takes no control). Throwaway: nothing in the library includes it.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_SKETCH_TOGGLED_H
#define CATENAE_SKETCH_TOGGLED_H

#include <cstddef>
#include <cstdint>

#include "catenae/one_to_one.h"
#include "catenae/port.h"
#include "catenae/span.h"
#include "catenae/stage_traits.h"
#include "catenae/unit.h"

namespace catenae_sketch {

/// Whether a `toggled` takes a level control.
enum class toggle : std::uint8_t {
    none, ///< no control: `run` of four arguments
    level ///< a level control: `run` of five and `run_held`
};


/// What every `toggled` declares.
template <typename S, std::size_t Ch>
struct toggled_common : catenae::one_to_one_immediate {
    using input_port                           = catenae::port<S, Ch>;
    using output_port                          = catenae::port<S, Ch>;
    using workspace                            = catenae::no_workspace;
    static constexpr bool is_in_place          = true;
    static constexpr bool rests_at_zero        = true;

    struct state {
        S held; // the level `run_held` holds, 0 until a control arrives
    };
};


/// The members that depend on the control: none of them here, as the primary.
template <typename S, std::size_t Ch, toggle Control>
struct toggled_core;


/// Without a control: `run` of four arguments, a copy.
template <typename S, std::size_t Ch>
struct toggled_core<S, Ch, toggle::none> : toggled_common<S, Ch> {
    using typename toggled_common<S, Ch>::state;
    using typename toggled_common<S, Ch>::workspace;

    std::size_t run(state&, workspace&, catenae::span<const S> in, catenae::span<S> out) const noexcept {
        for (std::size_t i = 0; i < in.size(); ++i) {
            out[i] = in[i];
        }
        return in.size() / Ch;
    }
};


/// With a level control: `run` of five arguments and `run_held`, and no `run` of four.
template <typename S, std::size_t Ch>
struct toggled_core<S, Ch, toggle::level> : toggled_common<S, Ch> {
    using typename toggled_common<S, Ch>::state;
    using typename toggled_common<S, Ch>::workspace;
    using controls = catenae::control_list<catenae::control_port<S, catenae::unit::level>>;

    std::size_t run(state& st, workspace&, catenae::span<const S> in, catenae::span<S> out,
                    catenae::span<const S> level) const noexcept {
        const std::size_t frames = in.size() / Ch;
        for (std::size_t frame = 0; frame < frames; ++frame) {
            st.held = level[frame];
            for (std::size_t c = 0; c < Ch; ++c) {
                out[frame * Ch + c] = in[frame * Ch + c] * st.held;
            }
        }
        return frames;
    }

    std::size_t run_held(state& st, workspace&, catenae::span<const S> in, catenae::span<S> out) const noexcept {
        for (std::size_t i = 0; i < in.size(); ++i) {
            out[i] = in[i] * st.held;
        }
        return in.size() / Ch;
    }
};


/// `toggled<S, Ch>`, a copy, or `toggled<S, Ch, toggle::level>`, a level control applied.
template <typename S, std::size_t Ch, toggle Control = toggle::none>
class toggled : public toggled_core<S, Ch, Control> {};

} // namespace catenae_sketch


namespace catenae {

template <typename S, std::size_t Ch, catenae_sketch::toggle Control>
struct is_stage<catenae_sketch::toggled<S, Ch, Control>> : std::true_type {};

} // namespace catenae

#endif // CATENAE_SKETCH_TOGGLED_H
