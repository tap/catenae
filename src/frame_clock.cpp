/// @file frame_clock.cpp
/// @brief The frame clock's two sides and its conversion (catenae/frame_clock.h).
//
// Copyright 2026 Timothy Place
//
// The state is a seqlock of two slots ordered by release and acquire on its words and no fence.
// The audio side writes the slot the latest buffer does not name, with release, then publishes the
// count, with release; it rewrites a slot two buffers after it was published, and begins to only
// after it has published the buffer in between. A producer acquires the count, then the slot's two
// words, and uses them only if the count has not moved since: a word of a rewrite, read by an
// acquire load of a release store, carries the count published before it, which the second read
// then sees. The argument and its orders are CAT-FRAME-CLOCK-004's.

#include "catenae/frame_clock.h"

#include <cstdint>

#include "catenae/compiler.h"

CATENAE_BEGIN_NAMESPACE


std::uint32_t frame_clock::begin(frame_clock_state& st, std::uint32_t ticks) const noexcept {
    // The count skips 0, which is no buffer yet: from 2^32 - 1 it goes to 2, so its low bit still
    // alternates and names the slot the latest does not.
    const std::uint32_t next  = detail::atomic_load_relaxed(st.published) + 1u;
    const std::uint32_t count = next == 0u ? 2u : next;
    const std::uint32_t slot  = count & 1u;
    const std::uint32_t first = st.next_frame;
    detail::atomic_store_release(st.frame[slot], first);
    detail::atomic_store_release(st.ticks[slot], ticks);
    detail::atomic_store_release(st.published, count); // the slot before its count
    return first;
}


void frame_clock::end(frame_clock_state& st, std::uint32_t frames) const noexcept {
    st.next_frame += frames;
}


namespace {

    /// floor(since r / n) exactly. The multiply by the ceiling's multiplier gives that or one more
    /// (the multiplier's error is below 2^-32 a tick, so below a frame over 2^32 ticks), and one
    /// more is told by a product of the integers and taken back.
    std::uint32_t fraction_since(const frame_clock_design& d, std::uint32_t since) noexcept {
        const std::uint64_t product = static_cast<std::uint64_t>(since) * d.frames_per_tick_q32;
        auto                frames  = static_cast<std::uint32_t>(product >> 32u);
        if (static_cast<std::uint64_t>(frames) * d.ticks_numerator
            > static_cast<std::uint64_t>(since) * d.fraction_numerator) {
            frames -= 1u;
        }
        return frames;
    }

} // namespace


std::uint32_t frame_clock::frames_since(std::uint32_t ticks) const noexcept {
    return ticks * m_design.whole_frames_per_tick + fraction_since(m_design, ticks);
}


std::uint32_t frame_clock::frames_until(std::uint32_t ticks) const noexcept {
    const std::uint32_t fraction = fraction_since(m_design, ticks);
    const std::uint32_t whole    = ticks * m_design.whole_frames_per_tick + fraction;
    const bool          partial  = static_cast<std::uint64_t>(fraction) * m_design.ticks_numerator
                         < static_cast<std::uint64_t>(ticks) * m_design.fraction_numerator;
    return partial ? whole + 1u : whole;
}


std::uint32_t frame_clock::stamp(frame_clock_state& st, std::uint32_t ticks) const noexcept {
    for (;;) {
        const std::uint32_t count = detail::atomic_load_acquire(st.published);
        if (count == 0u) {
            return 0u;
        }
        const std::uint32_t slot  = count & 1u;
        const std::uint32_t frame = detail::atomic_load_acquire(st.frame[slot]);
        const std::uint32_t began = detail::atomic_load_acquire(st.ticks[slot]);
        // The slot is whole if no later count was published: the next rewrites the other slot,
        // and the one after may already be rewriting this one.
        if (detail::atomic_load_relaxed(st.published) == count) {
            // A reading taken before the buffer began, which the audio side published between the
            // reading and this stamp, lies behind it: a frame of the buffer before.
            const std::uint32_t since = ticks - began;
            if (since < 0x80000000u) {
                return frame + frames_since(since);
            }
            return frame - frames_until(0u - since);
        }
    }
}


CATENAE_END_NAMESPACE
