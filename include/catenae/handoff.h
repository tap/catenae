/// @file handoff.h
/// @brief `handoff`: a ring of frames between two threads of one clock.
///
/// A producer thread pushes up to `Push` frames at a time into a ring of `Capacity` frames, and a
/// consumer thread pulls them. The ring pays out from a fill of `Target` frames, so its latency is
/// `Target` whichever side starts first. A pull that finds more than `Target` + 2 `Push` frames
/// drops the oldest above `Target` and counts a resync; one that finds too few pads with silence
/// and counts an underrun; a push the ring cannot hold drops its newest frames and counts an
/// overrun. It is Lamport's single-producer single-consumer queue (L. Lamport, "Specifying
/// Concurrent Program Modules", ACM TOPLAS 5(2), 1983, p. 205), its two indices counting frames
/// modulo 2^32, and it assumes one thread on each side and a configuration that does not change
/// while either runs.
///
/// | Contract   |                                                                                                 |
/// |------------|-------------------------------------------------------------------------------------------------|
/// | Ports      | `port<S, Ch>` pushed, the same pulled                                                           |
/// | Clocks     | shared: one producer thread, one consumer thread                                                |
/// | Configured | by its template arguments: `Capacity`, `Target` and the largest `Push`                          |
/// | State      | the ring and six 32-bit words; at rest all zero                                                 |
/// | Latency    | nominal `Target` frames: within `Push` while both sides keep time, 2 `Push` above after a stall |
/// | Limits     | a late start, a stall that is not trimmed, a small ring, after an overrun                       |
/// | Formats    | float, double, q15, q31, Q4.27                                                                  |
///
/// Its requirements, @reqref{CAT-HANDOFF-001} to @reqref{CAT-HANDOFF-016}, are in
/// `requirements/handoff.sdoc`, its four limits @reqref{CAT-HANDOFF-007} to
/// @reqref{CAT-HANDOFF-010}.
/// Its detailed design is <a href="../design/threads.html">`design/threads.md`</a>.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_HANDOFF_H
#define CATENAE_HANDOFF_H

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "catenae/check.h"
#include "catenae/compiler.h"
#include "catenae/fwd.h"
#include "catenae/junction_traits.h"
#include "catenae/namespace.h"
#include "catenae/port.h"
#include "catenae/ratio.h"
#include "catenae/sample_format.h"
#include "catenae/span.h"

CATENAE_BEGIN_NAMESPACE


/// What any thread may read of a handoff: each field one 32-bit word, read on its own.
struct handoff_report {
    std::uint32_t running;     ///< 1 while it pays out, 0 while it fills to its target
    std::uint32_t fill_frames; ///< frames held, never under the truth, at most the capacity
    std::uint32_t underruns;   ///< pulls it could not fill
    std::uint32_t overruns;    ///< pushes it could not hold
    std::uint32_t resyncs;     ///< pulls that found it late and dropped to the target
};


/// A single-producer single-consumer ring of `Capacity` frames of `port<S, Ch>`
/// that fills to `Target` frames before it pays out; `Push` is the largest push.
template <typename S, std::size_t Ch, std::size_t Capacity, std::size_t Target, std::size_t Push>
class handoff {
    static_assert(Capacity != 0 && (Capacity & (Capacity - 1)) == 0, "catenae: a handoff's capacity is a power of two");
    static_assert(Capacity <= 0x80000000u, "catenae: a handoff holds at most 2^31 frames");
    static_assert(Target != 0 && Push != 0, "catenae: a handoff's target and largest push are not zero");
    static_assert(Target <= Capacity && Push <= Capacity - Target,
                  "catenae: a handoff's capacity holds its target and one push");

  public:
    using sink_port   = port<S, Ch>; ///< what push takes
    using source_port = port<S, Ch>; ///< what pull fills

  private:
    using value_type                          = storage_t<S>;
    static constexpr std::uint32_t k_capacity = static_cast<std::uint32_t>(Capacity);
    static constexpr std::uint32_t k_target   = static_cast<std::uint32_t>(Target);

  public:
    static constexpr clocks      clocking = clocks::shared;  ///< two threads, one clock
    static constexpr ratio       rate_ratio{1, 1};           ///< a frame out for a frame in
    static constexpr std::size_t capacity_frames = Capacity; ///< a power of two
    static constexpr std::size_t target_frames   = Target;   ///< the fill it pays out from
    static constexpr std::size_t largest_push    = Push;     ///< the producer's largest push

    /// The fill above which a pull drops to `Target`: the fill on-time pulls of another size
    /// than the pushes can see, `Push` above it, and one push more for a pull that is late.
    static constexpr std::size_t high_water_frames = Target + 2 * Push;

    /// The ring and the words its two sides share: plain storage, at rest all zero.
    struct state {
        std::array<value_type, Capacity * Ch> ring;      ///< frame f at f % Capacity
        std::uint32_t                         head;      ///< frames pushed, wrapping; the producer's
        std::uint32_t                         tail;      ///< frames pulled or discarded; the consumer's
        std::uint32_t                         running;   ///< 1 while it pays out; the consumer's
        std::uint32_t                         underruns; ///< the consumer's count
        std::uint32_t                         overruns;  ///< the producer's count
        std::uint32_t                         resyncs;   ///< the consumer's count
    };

    using report_type = handoff_report; ///< what report returns

    /// Whether pulls of up to `largest_pull` frames never run it dry, when `quantum`
    /// divides every push and every pull (1 when their sizes vary).
    static constexpr bool serves(std::size_t largest_pull, std::size_t quantum) noexcept {
        return quantum != 0 && Push % quantum == 0 && Target + quantum >= largest_pull + Push;
    }

    /// The producer's thread, and only it: up to `Push` frames. Returns the frames kept;
    /// the rest, the newest, are dropped and counted as one overrun.
    [[nodiscard]] std::size_t push(state& st, span<const value_type> in) const noexcept {
        detail::check_always(in.size() % Ch == 0, check::input_not_whole_frames);
        const std::size_t asked = in.size() / Ch;
        detail::check_always(asked <= Push, check::push_too_large);
        const std::uint32_t head  = detail::atomic_load_relaxed(st.head);
        const std::uint32_t tail  = detail::atomic_load_acquire(st.tail);
        const std::size_t   room  = Capacity - static_cast<std::size_t>(head - tail);
        const std::size_t   taken = std::min(asked, room);
        copy_in(st, head, in.data(), taken);
        detail::atomic_store_release(st.head, head + static_cast<std::uint32_t>(taken));
        if (taken < asked) {
            detail::atomic_store_relaxed(st.overruns, detail::atomic_load_relaxed(st.overruns) + 1u);
        }
        return taken;
    }

    /// The consumer's thread, and only it: up to `Target` frames. Always fills `out`;
    /// what it could not supply is silence. Returns the real frames.
    [[nodiscard]] std::size_t pull(state& st, span<value_type> out) const noexcept {
        detail::check_always(out.size() % Ch == 0, check::input_not_whole_frames);
        const std::size_t want = out.size() / Ch;
        detail::check_always(want <= Target, check::pull_too_large);
        std::uint32_t       tail = detail::atomic_load_relaxed(st.tail);
        const std::uint32_t head = detail::atomic_load_acquire(st.head);
        std::uint32_t       fill = head - tail;
        if (detail::atomic_load_relaxed(st.running) == 0) {
            if (fill < k_target) {
                std::fill(out.begin(), out.end(), value_type{});
                return 0;
            }
            tail = head - k_target; // the oldest frames above the target, discarded
            fill = k_target;
            detail::atomic_store_relaxed(st.running, 1u);
        }
        else if (fill > k_high_water) {
            tail = head - k_target; // past the high water: at the target again
            fill = k_target;
            detail::atomic_store_relaxed(st.resyncs, detail::atomic_load_relaxed(st.resyncs) + 1u);
        }
        const std::size_t given = std::min(want, static_cast<std::size_t>(fill));
        copy_out(st, tail, out.data(), given);
        std::fill(out.begin() + static_cast<std::ptrdiff_t>(given * Ch), out.end(), value_type{});
        detail::atomic_store_release(st.tail, tail + static_cast<std::uint32_t>(given));
        if (given < want) {
            detail::atomic_store_relaxed(st.underruns, detail::atomic_load_relaxed(st.underruns) + 1u);
            detail::atomic_store_relaxed(st.running, 0u); // fill to the target again
        }
        return given;
    }

    /// The consumer's thread, while the producer runs: what is buffered is discarded,
    /// and it fills to the target again.
    void restart(state& st) const noexcept {
        detail::atomic_store_release(st.tail, detail::atomic_load_acquire(st.head));
        detail::atomic_store_relaxed(st.running, 0u);
    }

    /// Empty, and its counts zero. Only while neither side runs; a static state that was
    /// never used is at rest as it stands.
    void reset(state& st) const noexcept {
        detail::atomic_store_relaxed(st.head, 0u);
        detail::atomic_store_relaxed(st.tail, 0u);
        detail::atomic_store_relaxed(st.running, 0u);
        detail::atomic_store_relaxed(st.underruns, 0u);
        detail::atomic_store_relaxed(st.resyncs, 0u);
        detail::atomic_store_release(st.overruns, 0u);
    }

    /// Any thread. The consumer's index is read before the producer's, so the fill can
    /// only over-estimate while fewer than 2^32 - `Capacity` frames are pushed between the
    /// two reads (a report held between them for longer reads the count modulo 2^32); it is
    /// clamped to the capacity.
    report_type report(const state& st) const noexcept {
        // The atomic loads take a word they may read-modify-write (MSVC's is an
        // interlocked OR with 0), so the shared state is reached through a non-const view.
        state&              shared = const_cast<state&>(st);
        const std::uint32_t tail   = detail::atomic_load_acquire(shared.tail);
        const std::uint32_t head   = detail::atomic_load_acquire(shared.head);
        const std::uint32_t fill   = head - tail;
        return report_type{detail::atomic_load_relaxed(shared.running), fill < k_capacity ? fill : k_capacity,
                           detail::atomic_load_relaxed(shared.underruns), detail::atomic_load_relaxed(shared.overruns),
                           detail::atomic_load_relaxed(shared.resyncs)};
    }

    /// `Target` frames, and the most a pull's fill is from it: twice `Push`, above, after a
    /// stall; within `Push` while both sides keep time.
    junction_latency latency(const state&) const noexcept {
        return {static_cast<float>(Target), static_cast<float>(2 * Push)};
    }

  private:
    static constexpr std::uint32_t k_high_water = static_cast<std::uint32_t>(high_water_frames);

    /// `frames` frames from `values` into the ring from frame `at`, in at most two runs.
    static void copy_in(state& st, std::uint32_t at, const value_type* values, std::size_t frames) noexcept {
        const std::size_t start = (at & (k_capacity - 1u)) * Ch;
        const std::size_t first = std::min(frames * Ch, Capacity * Ch - start);
        std::copy(values, values + first, st.ring.begin() + static_cast<std::ptrdiff_t>(start));
        std::copy(values + first, values + frames * Ch, st.ring.begin());
    }

    /// `frames` frames from the ring from frame `at` into `values`, in at most two runs.
    static void copy_out(const state& st, std::uint32_t at, value_type* values, std::size_t frames) noexcept {
        const std::size_t start = (at & (k_capacity - 1u)) * Ch;
        const std::size_t first = std::min(frames * Ch, Capacity * Ch - start);
        std::copy(st.ring.begin() + static_cast<std::ptrdiff_t>(start),
                  st.ring.begin() + static_cast<std::ptrdiff_t>(start + first), values);
        std::copy(st.ring.begin(), st.ring.begin() + static_cast<std::ptrdiff_t>(frames * Ch - first), values + first);
    }
};


template <typename S, std::size_t Ch, std::size_t Capacity, std::size_t Target, std::size_t Push>
struct is_junction<handoff<S, Ch, Capacity, Target, Push>> : std::true_type {};


CATENAE_END_NAMESPACE

#endif // CATENAE_HANDOFF_H
