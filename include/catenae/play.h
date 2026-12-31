/// @file play.h
/// @brief `play`: a chain's call split at each packet due in it, the caller's handler between.
///
/// A packet stamped on another thread (`frame_clock`) and carried by a queue (`midi_queue`) is
/// applied `latency_frames` after its stamp. `play` takes a chain's call as the chain's `process`
/// takes it, with its `sources`: the frame clock, its state and the consumer's side of each queue,
/// each of its own capacity. It publishes the buffer to the clock, then runs the chain up to the
/// frame the earliest due packet falls on, calls `handle(packet, frame)` on the audio thread, takes
/// the packet from its queue and goes on, and runs the rest of the call after the last. What a
/// packet does is the handler's: it sets a design, which is between two of the chain's calls, or
/// writes a control's values from its frame on. The handler does not touch the queues. At one
/// frame the lower queue's packet comes first, each queue's own order kept; a packet whose frame
/// has passed is applied where the call stands and counted late; one due at the call's length is
/// the next call's. The whole call is checked once at its entry, a call of no frames too, before
/// the buffer is published, before any piece runs and before any item is handled or taken: the
/// chain's own entry's checks, made by its `check_call`, which at the audit level are also those
/// of its state, its backings and its buffers' overlaps; then a call longer than the clock's
/// latency is refused. The pieces run by the chain's `run_call`, which trusts that check for the
/// caller's buffers and, at the audit level, makes the chain's checks of its state, its backings
/// and a control over the output again for each piece, as a handler left them. A packet lands on
/// its frame exactly in a stage with only frame-synchronous stages of ratio 1 ahead of it, and on
/// frame f R behind stages whose rate R ahead of it is an integer, the chain's input group 1. A
/// chain whose input group is above 1 cannot be cut at any frame and does not compile. Any queue
/// whose item has a `stamp`, a `std::uint32_t` as the frame clock gives one, and a `what` is played
/// the same way, the handler given its `what`.
///
/// An item is late, with no call longer than the latency, for one of four reasons: its producer
/// was held between its reading and its push past its frame; its reading was taken just before a
/// buffer began and it was pushed after that buffer's call looked at its queue; its stamp is below
/// the one before it in its queue; or the audio side counted frames it missed, `end(state, missed)`
/// after a stall, past the item's frame, so that no call held that frame and the item is applied
/// where the call that resumes stands. Pushed before the call looks at its queue, in stamp order,
/// with no frames counted past it, an item is on time.
///
/// | Contract |                                                                                       |
/// |----------|---------------------------------------------------------------------------------------|
/// | Takes    | what the chain's `process` takes: views, containers, channels, controls and a key      |
/// | Returns  | what `process` returns: nothing for a fixed extent through a frame-synchronous chain   |
/// | Checks   | once, at its entry: the chain's `check_call`, then `call_above_latency` (13)           |
/// | Due      | a stamp plus the latency at or before the call's last frame; its frame within the call |
/// | Late     | a frame passed, one of four reasons: applied where the call stands, counted in `late` |
/// | Order    | by frame; at one frame the lower queue first; each queue's order kept                  |
/// | Refuses  | a chain whose `input_group` is above 1; a stamp that is no `std::uint32_t`            |
/// | Thread   | the audio thread: the consumer of every queue and the clock's writer                  |
/// | Distance | signed, of 32 bits: a stamp plus the latency 2^31 frames past the call reads as passed |
/// | Limits   | exact behind stages of ratio 1, at f R behind an integer rate R; a stamp's own error   |
///
/// Its requirements, @reqref{CAT-PLAY-001} to @reqref{CAT-PLAY-010}, are in
/// `requirements/play.sdoc`, its limits @reqref{CAT-PLAY-008} to @reqref{CAT-PLAY-010}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_PLAY_H
#define CATENAE_PLAY_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <tuple>
#include <type_traits>
#include <utility>

#include "catenae/chain.h"
#include "catenae/check.h"
#include "catenae/frame_clock.h"
#include "catenae/midi.h"
#include "catenae/namespace.h"
#include "catenae/queue.h"
#include "catenae/span.h"

CATENAE_BEGIN_NAMESPACE


/// The consumer's side of what a call drains: the frame clock, its state, each queue's state,
/// and the count of items applied after their frame. Each queue is a `queue<T, Capacity>` whose
/// item has a `stamp`, a `std::uint32_t`, and a `what`.
template <typename... Queues>
struct sources_of {
    const frame_clock*                     clock;       ///< the frame clock
    frame_clock_state*                     clock_state; ///< its state, which `play` writes
    std::tuple<typename Queues::state*...> queues;      ///< each queue's state, taken from
    std::uint32_t                          late;        ///< items applied after their frame
};


/// The MIDI queues' sources, each queue of its own capacity.
template <std::size_t... Capacities>
using sources = sources_of<midi_queue<Capacities>...>;


namespace detail {

    /// Whether a caller's buffer is of a fixed extent, as the chain's fixed entries take one.
    template <typename T>
    struct play_extent : std::false_type {
        static constexpr std::size_t k_values = 0;
    };

    template <typename V, std::size_t N>
    struct play_extent<std::array<V, N>> : std::bool_constant<std::is_arithmetic<V>::value> {
        static constexpr std::size_t k_values = N;
    };

    template <typename V, std::size_t N>
    struct play_extent<V[N]> : std::bool_constant<std::is_arithmetic<V>::value> {
        static constexpr std::size_t k_values = N;
    };

    template <typename V, std::size_t E>
    struct play_extent<span<V, E>> : std::bool_constant<E != dynamic_extent> {
        static constexpr std::size_t k_values = E;
    };

    /// Whether a queue's item is timed as the frame clock stamps one: its `stamp` a
    /// `std::uint32_t`, which wraps where the clock's frames do.
    template <typename Queue, typename = void>
    struct play_stamped : std::false_type {};

    template <typename Queue>
    struct play_stamped<Queue, std::void_t<decltype(std::declval<typename Queue::value_type&>().stamp)>>
    : std::is_same<decltype(std::declval<typename Queue::value_type&>().stamp), std::uint32_t> {};

    /// A caller's input as the chain's input view, of dynamic extent: what converts to one, or a
    /// planar chain's channels in the caller's own containers.
    template <typename Port, typename In>
    typename Port::input_view play_in(const In& in) noexcept {
        if constexpr (std::is_convertible<const In&, typename Port::input_view>::value) {
            return typename Port::input_view(in);
        }
        else {
            return views<Port>::in_of_channels(in);
        }
    }

    /// A caller's output the same way, written in place.
    template <typename Port, typename Out>
    typename Port::output_view play_out(Out& out) noexcept {
        if constexpr (std::is_convertible<Out&, typename Port::output_view>::value) {
            return typename Port::output_view(out);
        }
        else {
            return views<Port>::out_of_channels(out);
        }
    }

    /// A control's or a key's `n` frames from frame `at`, each frame its width's values.
    template <std::size_t Width, typename Stage, typename Unit, typename V, std::size_t E>
    control_view<Stage, Unit, V, dynamic_extent> play_piece(const control_view<Stage, Unit, V, E>& c, std::size_t at,
                                                            std::size_t n) noexcept {
        return control_view<Stage, Unit, V, dynamic_extent>(c.values().subspan(at * Width, n * Width));
    }

    /// Queue `I`'s front folded into the earliest due so far: its frame in the call, or where
    /// the call stands for one whose frame has passed; the lower queue first at one frame.
    template <std::size_t I, typename... Queues>
    void play_scan(sources_of<Queues...>& src, std::uint32_t first, std::uint32_t latency, std::size_t frames,
                   std::size_t done, std::size_t& which, std::size_t& at, bool& late) noexcept {
        using queue_t     = std::tuple_element_t<I, std::tuple<Queues...>>;
        const auto* front = queue_t{}.front(*std::get<I>(src.queues));
        if (front == nullptr) {
            return;
        }
        // The frame it falls due on, counted from the call's first, as a signed distance: a
        // stamp plus the latency is within 2^31 frames of the call's first frame. The clock
        // refuses a latency of 2^31 frames or more.
        const auto due = static_cast<std::int32_t>(front->stamp + latency - first);
        if (due >= 0 && static_cast<std::size_t>(due) >= frames) {
            return; // due at or after the call's length: a later call's
        }
        const bool        passed = due < 0 || static_cast<std::size_t>(due) < done;
        const std::size_t f      = passed ? done : static_cast<std::size_t>(due);
        if (which == sizeof...(Queues) || f < at) {
            which = I;
            at    = f;
            late  = passed;
        }
    }

    template <typename... Queues, std::size_t... Is>
    void play_earliest(sources_of<Queues...>& src, std::uint32_t first, std::uint32_t latency, std::size_t frames,
                       std::size_t done, std::size_t& which, std::size_t& at, bool& late,
                       std::index_sequence<Is...>) noexcept {
        // With no queue the fold names nothing, so each parameter is named here.
        static_cast<void>(src);
        static_cast<void>(first);
        static_cast<void>(latency);
        static_cast<void>(frames);
        static_cast<void>(done);
        static_cast<void>(which);
        static_cast<void>(at);
        static_cast<void>(late);
        (detail::play_scan<Is>(src, first, latency, frames, done, which, at, late), ...);
    }

    /// The front of queue `which` handed to the handler at `at`, then taken.
    template <std::size_t I, typename... Queues, typename Handle>
    void play_take(sources_of<Queues...>& src, std::size_t which, std::size_t at, Handle& handle) noexcept {
        if constexpr (I < sizeof...(Queues)) {
            if (which == I) {
                using queue_t = std::tuple_element_t<I, std::tuple<Queues...>>;
                const queue_t q{};
                auto&         st   = *std::get<I>(src.queues);
                const auto*   item = q.front(st); // the front play_scan found, which only play takes
                if (item != nullptr) {
                    handle(item->what, at);
                    q.pop(st);
                }
                return;
            }
            detail::play_take<I + 1>(src, which, at, handle);
        }
        else {
            static_cast<void>(src);
            static_cast<void>(which);
            static_cast<void>(at);
            static_cast<void>(handle);
        }
    }

    /// Whether the chain takes a call's controls and key, asked as its own entry asks it.
    template <typename Chain, std::size_t Frames, typename... Cs>
    constexpr bool play_accepts() noexcept {
        if constexpr (Chain::controls::size == 0 && sizeof...(Cs) == 0) {
            return true;
        }
        else {
            using facts = call_facts<Frames, typename Chain::controls, Cs...>;
            return facts::k_takes && facts::k_views && facts::k_stage && facts::k_unit && facts::k_once && facts::k_all
                   && facts::k_values && facts::k_lengths;
        }
    }

    /// The values a frame of a control (1) or a key (its channels).
    template <typename Chain, typename C>
    constexpr std::size_t play_width() noexcept {
        return call_facts<dynamic_extent, typename Chain::controls, C>::template k_width<C>;
    }

    /// The call checked once at its entry by the chain's own entry's checks, before the buffer is
    /// published and before any item is handled, then split at each item due in it. The pieces
    /// run by the chain's `run_call`: each is whole frames, its controls and key cut to its
    /// length, and a chain of input group 1 writes a count of frames that is its type's, so the
    /// whole call's room is the pieces' whatever a handler did between them.
    template <typename Chain, typename... Queues, typename Handle, typename... Cs>
    std::size_t play_split(const Chain& chain, typename Chain::state& st, typename Chain::workspace& ws,
                           typename Chain::input_port::input_view in, typename Chain::output_port::output_view out,
                           sources_of<Queues...>& src, std::uint32_t ticks, Handle& handle, const Cs&... cs) noexcept {
        using in_v  = views<typename Chain::input_port>;
        using out_v = views<typename Chain::output_port>;
        chain.check_call(st, in, out, cs...);
        const std::size_t   frames  = in_v::frames(in);
        const frame_clock&  clock   = *src.clock;
        const std::uint32_t latency = clock.latency_frames();
        check_always(frames <= latency, check::call_above_latency);
        const std::uint32_t   first    = clock.begin(*src.clock_state, ticks);
        constexpr std::size_t n_queues = sizeof...(Queues);
        std::size_t           done     = 0;
        std::size_t           written  = 0;
        for (;;) {
            std::size_t which = n_queues;
            std::size_t at    = frames;
            bool        late  = false;
            detail::play_earliest(src, first, latency, frames, done, which, at, late,
                                  std::index_sequence_for<Queues...>{});
            if (at > done) {
                const std::size_t n = at - done;
                written += chain.run_call(st, ws, in_v::slice(in, done, n),
                                          out_v::slice(out, written, out_v::frames(out) - written),
                                          detail::play_piece<play_width<Chain, Cs>()>(cs, done, n)...);
                done = at;
            }
            if (which == n_queues) {
                break;
            }
            src.late += late ? 1u : 0u;
            detail::play_take<0>(src, which, at, handle);
        }
        clock.end(*src.clock_state, static_cast<std::uint32_t>(frames));
        return written;
    }

} // namespace detail


/// A chain's call split at each item due in it, `handle(what, frame)` called between the
/// pieces on the audio thread, `frame` the item's within the call. It takes, checks and returns
/// what the chain's `process` does; `ticks` is the clock's counter when the buffer began.
/// `play(voice, m.state, m.workspace, in, out, src, ticks, handler, control<cutoff, unit>(sweep))`.
template <typename Chain, typename In, typename Out, typename... Queues, typename Handle, typename... Cs>
auto play(const Chain& chain, typename Chain::state& st, typename Chain::workspace& ws, const In& in, Out&& out,
          sources_of<Queues...>& src, std::uint32_t ticks, Handle&& handle,
          const Cs&... cs) noexcept -> decltype(chain.process(st, ws, in, out, cs...)) {
    using result   = decltype(chain.process(st, ws, in, out, cs...));
    using in_port  = typename Chain::input_port;
    using out_port = typename Chain::output_port;
    using in_t     = std::remove_cv_t<In>;
    using out_t    = std::remove_cv_t<std::remove_reference_t<Out>>;
    static_assert(Chain::input_group == 1,
                  "catenae: play cuts a call at an item's frame, so its chain takes any count of frames: a chain "
                  "whose input_group is above 1 cannot be played; give it its items at a buffer's start");
    constexpr bool stamps = (detail::play_stamped<Queues>::value && ...);
    static_assert(stamps, "catenae: play times an item by its stamp, a frame of the frame clock's: each queue's "
                          "item has a member stamp that is a std::uint32_t");
    constexpr bool        fixed = detail::play_extent<in_t>::value && detail::play_extent<out_t>::value;
    constexpr std::size_t frames_in =
        fixed ? detail::play_extent<in_t>::k_values / in_port::values_per_frame : dynamic_extent;
    if constexpr (Chain::input_group != 1 || !stamps) {
        static_cast<void>(chain);
        static_cast<void>(st);
        static_cast<void>(ws);
        static_cast<void>(in);
        static_cast<void>(out);
        static_cast<void>(src);
        static_cast<void>(ticks);
        static_cast<void>(handle);
        (static_cast<void>(cs), ...);
        if constexpr (!std::is_void<result>::value) {
            return 0;
        }
    }
    else if constexpr (!detail::play_accepts<Chain, frames_in, Cs...>()) {
        // The chain's own entry prints its refusal, and nothing else is asked.
        return chain.process(st, ws, in, out, cs...);
    }
    else {
        if constexpr (fixed) {
            static_assert(detail::play_extent<in_t>::k_values % in_port::values_per_frame == 0,
                          "catenae: a fixed input extent is a whole number of frames");
            static_assert(detail::play_extent<out_t>::k_values
                              >= Chain::max_outputs_for(frames_in) * out_port::values_per_frame,
                          "catenae: a fixed output extent holds max_outputs_for of the input extent");
        }
        auto&             target  = out;
        const std::size_t written = detail::play_split(chain, st, ws, detail::play_in<in_port>(in),
                                                       detail::play_out<out_port>(target), src, ticks, handle, cs...);
        if constexpr (std::is_void<result>::value) {
            static_cast<void>(written);
        }
        else {
            return written;
        }
    }
}


/// The same over one instance's memory.
template <typename Chain, typename In, typename Out, typename... Queues, typename Handle, typename... Cs>
auto play(const Chain& chain, memory<typename Chain::state, typename Chain::workspace>& m, const In& in, Out&& out,
          sources_of<Queues...>& src, std::uint32_t ticks, Handle&& handle,
          const Cs&... cs) noexcept -> decltype(chain.process(m.state, m.workspace, in, out, cs...)) {
    return catenae::play(chain, m.state, m.workspace, in, std::forward<Out>(out), src, ticks,
                         std::forward<Handle>(handle), cs...);
}


CATENAE_END_NAMESPACE

#endif // CATENAE_PLAY_H
