/// @file feeding.h
/// @brief `feeding`: a chain that writes into a junction, on the junction's producer thread.
///
/// `feeding(junction, junction_state, chain, st, ws, in)` runs a chain over the caller's input a
/// chunk at a time, on the junction's producer thread, and pushes what each chunk wrote, so the
/// junction holds what the chain alone would write, in order. A push is one chunk's output, at
/// most `max_outputs_for(chunk)` frames, and the types prove that the junction's largest push
/// holds it, so no size of input makes it push more. It checks what `process` checks where the
/// caller's buffers enter, and returns the frames the junction kept: fewer than the chain wrote
/// is an overrun. It assumes that one thread pushes, the junction's producer.
///
/// | Contract  |                                                                                          |
/// |-----------|------------------------------------------------------------------------------------------|
/// | Joins     | a chain's output port to a junction's sink port: the same type (a joint)                 |
/// | State     | `feeding_state<Chain>`: the chain's state                                                |
/// | Workspace | `feeding_workspace<Chain>`: the chain's workspace and one chunk in transit               |
/// | Pushes    | one a chunk: up to `max_outputs_for(chunk)` frames, within the junction's `largest_push` |
/// | Checks    | as `process`: whole frames in, and the chain reset at the audit level                    |
/// | Returns   | the frames the junction kept; fewer than the chain wrote is an overrun                   |
///
/// Its requirements, @reqref{CAT-FEEDING-001} to @reqref{CAT-FEEDING-003}, are in
/// `requirements/feeding.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_FEEDING_H
#define CATENAE_FEEDING_H

#include <algorithm>
#include <array>
#include <cstddef>
#include <type_traits>

#include "catenae/chain.h"
#include "catenae/detail/views.h"
#include "catenae/fwd.h"
#include "catenae/junction_traits.h"
#include "catenae/namespace.h"
#include "catenae/port.h"

CATENAE_BEGIN_NAMESPACE


/// What `feeding` needs while a call runs: the chain's workspace and one chunk of its
/// output, on its way to the junction.
template <typename Chain>
struct feeding_scratch {
    using output_port = typename Chain::output_port; ///< the chain's output, the junction's sink

    /// The most frames one chunk of the chain writes: the largest push it makes.
    static constexpr std::size_t largest_push = Chain::max_outputs_for(Chain::chunk);

    workspace_of<Chain> chain; ///< the chain's own
    std::array<typename output_port::value_type, largest_push * output_port::values_per_frame>
        made; ///< one chunk's output, in transit
};


/// The producer side's state: the chain's own.
template <typename Chain>
using feeding_state = state_of<std::remove_cv_t<Chain>>;

/// The producer side's workspace.
template <typename Chain>
using feeding_workspace = feeding_scratch<std::remove_cv_t<Chain>>;


/// Runs `chain` over `in` a chunk at a time and pushes what it writes into
/// `junction`, on the junction's producer thread. Returns the frames the junction kept.
template <typename Junction, typename Chain>
[[nodiscard]] std::size_t feeding(const Junction& junction, state_of<Junction>& junction_state, const Chain& chain,
                                  feeding_state<Chain>& st, feeding_workspace<Chain>& ws,
                                  typename Chain::input_port::input_view in) noexcept {
    using traits    = junction_traits<Junction>;
    using out_port  = typename Chain::output_port;
    using in_views  = detail::views<typename Chain::input_port>;
    using out_views = detail::views<out_port>;
    static_assert(traits::opted_in, "catenae: feeding pushes into a junction, which opts in through is_junction");
    static_assert(!stage_traits<std::remove_cv_t<Chain>>::has_key, "catenae: feeding<> carries no key");
    static_assert(!stage_traits<std::remove_cv_t<Chain>>::has_backing, "catenae: feeding<> carries no backing");
    static_assert(!stage_traits<std::remove_cv_t<Chain>>::has_controls, "catenae: feeding<> carries no control");
    static_assert(joint<0, out_port, typename traits::sink_port>::value, "the chain's output is the sink port");
    static_assert(feeding_scratch<std::remove_cv_t<Chain>>::largest_push <= traits::largest_push,
                  "catenae: one chunk of the chain writes more frames than the junction's largest push: give the "
                  "chain a smaller chunk (with_chunk) or the junction a larger push");
    constexpr std::size_t cap = feeding_scratch<std::remove_cv_t<Chain>>::largest_push;
    check_always(in_views::whole(in), check::input_not_whole_frames);
    const std::size_t frames = in_views::frames(in);
    std::size_t       kept   = 0;
    for (std::size_t done = 0; done < frames; done += Chain::chunk) {
        const std::size_t n = std::min(Chain::chunk, frames - done);
        const std::size_t made =
            chain.process(st, ws.chain, in_views::slice(in, done, n), out_views::out_of(ws.made.data(), cap, cap));
        kept += junction.push(junction_state, out_views::in_of(ws.made.data(), cap, made));
    }
    return kept;
}


CATENAE_END_NAMESPACE

#endif // CATENAE_FEEDING_H
