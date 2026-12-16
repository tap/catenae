/// @file fed_by.h
/// @brief `fed_by`: a chain that reads from a junction and delivers exactly the frames asked for.
///
/// `fed_by(junction, junction_state, chain, st, ws, out)` fills `out` with exactly the frames asked
/// for, on the junction's consumer thread: first from the holdover, what the last request's final
/// chunk wrote beyond it, then from at most one pull of exactly the input the rest needs, run
/// through the chain, since a junction may clock a servo or a fill policy from its pulls. The
/// largest request, `MaxRequest`, sizes the pull's staging and fixes `largest_pull`, the most
/// input a request needs from the states the pull side reaches, which the junction must serve.
/// At the end of the stream `flush` pays out the holdover and then the chain's tail, pulling
/// nothing, and `flushed` says when both are out. It assumes that one thread pulls, the
/// junction's consumer.
///
/// | Contract  |                                                                                                  |
/// |-----------|--------------------------------------------------------------------------------------------------|
/// | Joins     | a junction's source port to a chain's input port: the same type (a joint)                        |
/// | State     | `fed_by_state<Chain>`: the chain's state, the holdover and `starved`                             |
/// | Workspace | `fed_by_workspace<Chain, MaxRequest>`: the chain's workspace and one pull's staging              |
/// | Pulls     | at most one a request, none when the holdover covers it; at most `largest_pull` frames           |
/// | Checks    | the junction serves `largest_pull` (compile time); whole frames, at most `MaxRequest` (boundary) |
/// | Returns   | the frames asked for, always; input the junction supplied as silence counts in `starved`         |
/// | End       | `flush`: the holdover, then the chain's tail, pulling nothing; then `flushed`                    |
/// | Limits    | a planar output port                                                                             |
///
/// Its requirements, @reqref{CAT-FED-BY-001} to @reqref{CAT-FED-BY-006}, are in
/// `requirements/fed_by.sdoc`, its limit @reqref{CAT-FED-BY-005}.
/// Its detailed design is <a href="../design/threads.html">`design/threads.md`</a>.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_FED_BY_H
#define CATENAE_FED_BY_H

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <tuple>
#include <type_traits>

#include "catenae/chain.h"
#include "catenae/check.h"
#include "catenae/detail/arrival.h"
#include "catenae/detail/views.h"
#include "catenae/fwd.h"
#include "catenae/junction_traits.h"
#include "catenae/namespace.h"
#include "catenae/narrow.h"
#include "catenae/port.h"
#include "catenae/span.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// T(d): the fewest input frames whose output from rest reaches d frames, by
    /// bisection below `high`, which reaches it.
    template <typename Chain>
    constexpr std::size_t inputs_reaching(std::size_t d, std::size_t high) noexcept {
        if (d == 0) {
            return 0;
        }
        std::size_t low = 0; // writes fewer than d; `high` writes at least d
        while (high - low > 1) {
            const std::size_t mid = low + (high - low) / 2;
            if (Chain::outputs_from_rest(mid) >= d) {
                high = mid;
            }
            else {
                low = mid;
            }
        }
        return high;
    }

    /// The most input frames one request of k frames needs behind fed_by. After every
    /// pull the chain has taken T(D), D the frames delivered so far (a pull takes the
    /// fewest that reach the request), so a request of k pulls T(D + k) - T(D), largest at
    /// k. With G the input group and P its output, T(D + P) = T(D) + G for D >= 1 when the
    /// count from rest repeats, O(t + G) = O(t) + P: so D from 0 to P is every case. A
    /// count that does not repeat is bounded from any state instead.
    template <typename Chain>
    constexpr std::size_t reachable_pull(std::size_t k) noexcept {
        const std::size_t     bound = most_frames_in(Chain::rate_ratio, Chain::max_shortfall, Chain::max_lead, k);
        constexpr std::size_t group = Chain::input_group;
        constexpr std::size_t per_group =
            narrow<std::size_t>(std::uint64_t{group} * Chain::rate_ratio.up / Chain::rate_ratio.down);
        if (per_group == 0) {
            return bound;
        }
        for (std::size_t t = 0; t < group; ++t) {
            if (Chain::outputs_from_rest(t + group) != Chain::outputs_from_rest(t) + per_group) {
                return bound;
            }
        }
        std::size_t largest = 0;
        for (std::size_t d = 0; d <= per_group; ++d) {
            // O(G j) = P j, so G ceil(d / P) reaches d.
            const std::size_t from = inputs_reaching<Chain>(d, group * ((d + per_group - 1) / per_group));
            const std::size_t to   = inputs_reaching<Chain>(d + k, group * ((d + k + per_group - 1) / per_group));
            largest                = std::max(largest, to - from);
        }
        return largest;
    }

} // namespace detail


/// What the pull side remembers: the chain's state, what a request's last chunk wrote
/// beyond it, and how many input frames the junction has supplied as silence.
template <typename Chain>
struct fed_by_memory {
    using output_port = typename Chain::output_port; ///< the chain's output, the request's port
    static_assert(!stage_traits<Chain>::has_key, "catenae: fed_by<> carries no key");
    static_assert(!stage_traits<Chain>::has_controls, "catenae: fed_by<> carries no control");
    static_assert(!detail::k_is_planar<output_port>,
                  "catenae: fed_by writes an interleaved port; a planar one arrives with a junction that has one");

    /// The most frames a request can be overshot by: one more input frame writes at most
    /// max_outputs_for(1), and the request was not yet met without it.
    static constexpr std::size_t holdover_frames = Chain::max_outputs_for(1) - 1;

    state_of<Chain> chain; ///< the chain's own

    /// What the last chunk wrote beyond its request (at least one frame of room).
    std::array<typename output_port::value_type,
               (holdover_frames == 0 ? 1 : holdover_frames) * output_port::values_per_frame>
                holdover;
    std::size_t held;    ///< frames waiting in the holdover
    std::size_t starved; ///< input frames the junction supplied as silence, since reset
};


/// What the pull side needs while a call runs: the chain's workspace, the staging for one
/// pull, and one chunk of the chain's output.
template <typename Chain, std::size_t MaxRequest>
struct fed_by_scratch {
    static_assert(MaxRequest != 0, "catenae: fed_by's largest request is at least one frame");
    using input_port  = typename Chain::input_port;  ///< the junction's source, the chain's input
    using output_port = typename Chain::output_port; ///< the chain's output, the request's port

    /// The most input frames one request needs, from the states fed_by reaches: its single
    /// pull's size (CAT-FED-BY-003).
    static constexpr std::size_t largest_pull = detail::reachable_pull<Chain>(MaxRequest);

    /// The most frames a request asks for.
    static constexpr std::size_t largest_request = MaxRequest;

    workspace_of<Chain> chain; ///< the chain's own
    std::array<typename input_port::value_type, largest_pull * input_port::values_per_frame>
        staging; ///< one pull's frames
    std::array<typename output_port::value_type,
               Chain::max_outputs_for(Chain::chunk) * output_port::values_per_frame>
        made; ///< the last chunk's output
};


/// The pull side's state.
template <typename Chain>
using fed_by_state = fed_by_memory<std::remove_cv_t<Chain>>;

/// The pull side's workspace, for requests of up to `MaxRequest` frames.
template <typename Chain, std::size_t MaxRequest>
using fed_by_workspace = fed_by_scratch<std::remove_cv_t<Chain>, MaxRequest>;


namespace detail {

    /// Up to `want` frames from the holdover into `out`, the rest moved to its front;
    /// returns the frames given. It never holds more than its own room, which bounding
    /// `held` by it tells the compiler too: inlined, GCC 13 cannot see the invariant and
    /// calls the copies out of bounds (-Warray-bounds).
    template <typename Chain>
    std::size_t from_holdover(fed_by_memory<Chain>& st, span<typename Chain::output_port::value_type> out,
                              std::size_t want) noexcept {
        constexpr std::size_t width = Chain::output_port::values_per_frame;
        constexpr std::size_t room  = std::tuple_size<std::remove_reference_t<decltype(st.holdover)>>::value / width;
        check_audit(st.held <= room, check::invariant);
        const std::size_t held = std::min(st.held, room);
        const std::size_t done = std::min(held, want);
        std::copy(st.holdover.begin(), st.holdover.begin() + static_cast<std::ptrdiff_t>(done * width), out.begin());
        std::copy(st.holdover.begin() + static_cast<std::ptrdiff_t>(done * width),
                  st.holdover.begin() + static_cast<std::ptrdiff_t>(held * width), st.holdover.begin());
        st.held = held - done;
        return done;
    }

} // namespace detail


/// The pull side at rest: the chain reset, nothing held, nothing starved.
template <typename Chain>
void reset(const Chain& chain, fed_by_memory<Chain>& st) noexcept {
    chain.reset(st.chain);
    st.held    = 0;
    st.starved = 0;
}


/// Fills `out` with exactly the frames asked for: from the holdover, then from at
/// most one pull on `junction` run through `chain`. Returns the frames asked for.
template <typename Junction, typename Chain, std::size_t MaxRequest>
[[nodiscard]] std::size_t fed_by(const Junction& junction, state_of<Junction>& junction_state, const Chain& chain,
                                 fed_by_memory<Chain>& st, fed_by_scratch<Chain, MaxRequest>& ws,
                                 span<typename Chain::output_port::value_type> out) noexcept {
    using traits                = junction_traits<Junction>;
    using scratch               = fed_by_scratch<Chain, MaxRequest>;
    using in_port               = typename Chain::input_port;
    using out_value             = typename Chain::output_port::value_type;
    using in_views              = detail::views<in_port>;
    constexpr std::size_t width = Chain::output_port::values_per_frame;
    constexpr std::size_t cap   = Chain::max_outputs_for(Chain::chunk);
    static_assert(traits::opted_in, "catenae: fed_by pulls from a junction, which opts in through is_junction");
    static_assert(joint<0, typename traits::source_port, in_port>::value, "the source port is the chain's input");
    static_assert(traits::serves(scratch::largest_pull, 1),
                  "catenae: the junction does not serve this pull side: its target is below the largest pull "
                  "plus its largest push, less one");
    detail::check_always(out.size() % width == 0, check::input_not_whole_frames);
    const std::size_t want = out.size() / width;
    detail::check_always(want <= MaxRequest, check::request_too_large);

    // The holdover first: a request it covers makes no pull. It never holds more than its
    // own room, which bounding `held` by it tells the compiler too: inlined, GCC 13 cannot
    // see the invariant and calls the copies out of bounds (-Warray-bounds).
    std::size_t done = detail::from_holdover(st, out, want);
    if (done == want) {
        return want;
    }

    // One pull of exactly the frames the rest of the request needs.
    const std::size_t n = chain.frames_needed(st.chain, want - done);
    detail::check_audit(n <= scratch::largest_pull, check::pull_above_staging);
    const std::size_t real =
        junction.pull(junction_state, in_views::out_of(ws.staging.data(), scratch::largest_pull, n));
    st.starved += n - real;

    // All but the last chunk's worth goes straight to `out`: n is the fewest that reach the
    // request, so fewer cannot overshoot it. The last chunk may, into the holdover.
    const std::size_t last  = std::min(n, Chain::chunk);
    const std::size_t first = n - last;
    done += chain.process(st.chain, ws.chain, in_views::in_of(ws.staging.data(), scratch::largest_pull, first),
                          out.subspan(done * width, (want - done) * width));
    const std::size_t made = chain.process(
        st.chain, ws.chain, in_views::slice(in_views::in_of(ws.staging.data(), scratch::largest_pull, n), first, last),
        span<out_value>(ws.made.data(), cap * width));
    const std::size_t taken = std::min(made, want - done);
    std::copy(ws.made.begin(), ws.made.begin() + static_cast<std::ptrdiff_t>(taken * width),
              out.begin() + static_cast<std::ptrdiff_t>(done * width));
    st.held = made - taken; // the overshoot waits for the next request
    detail::check_audit(st.held <= fed_by_memory<Chain>::holdover_frames, check::invariant);
    std::copy(ws.made.begin() + static_cast<std::ptrdiff_t>(taken * width),
              ws.made.begin() + static_cast<std::ptrdiff_t>(made * width), st.holdover.begin());
    detail::check_audit(done + taken == want, check::invariant);
    return want;
}


/// The end of the stream on the pull side, resumable, pulling nothing: what the
/// holdover keeps, then the chain's flush (its tail of zeros), as much as `out` takes.
/// Returns the frames written; `out` holds at least a burst, max_outputs_for(1) frames.
template <typename Chain, std::size_t MaxRequest>
[[nodiscard]] std::size_t flush(const Chain& chain, fed_by_memory<Chain>& st, fed_by_scratch<Chain, MaxRequest>& ws,
                                span<typename Chain::output_port::value_type> out,
                                tail                                          which = tail::practical) noexcept {
    constexpr std::size_t width = Chain::output_port::values_per_frame;
    constexpr std::size_t burst = Chain::max_outputs_for(1);
    detail::check_always(out.size() % width == 0, check::input_not_whole_frames);
    const std::size_t want = out.size() / width;
    detail::check_always(want >= burst, check::flush_output_too_small);
    const std::size_t done = detail::from_holdover(st, out, want);
    if (st.held != 0 || want - done < burst) {
        return done; // the holdover filled it, or what is left cannot take a burst
    }
    return done + chain.flush(st.chain, ws.chain, out.subspan(done * width), which);
}


/// Whether the pull side's flush is finished: nothing held, and the chain's tail fed.
template <typename Chain>
[[nodiscard]] bool flushed(const Chain& chain, const fed_by_memory<Chain>& st, tail which = tail::practical) noexcept {
    return st.held == 0 && chain.flush_remaining(st.chain, which) == 0;
}


CATENAE_END_NAMESPACE

#endif // CATENAE_FED_BY_H
