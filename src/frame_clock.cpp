/// @file frame_clock.cpp
/// @brief The frame clock's two sides and its conversion (catenae/frame_clock.h).
//
// Copyright 2026 Timothy Place
//
// The state is a seqlock of two slots ordered by release and acquire on its words and no fence.
// The audio side, publishing a buffer, writes the slot the latest buffer does not name, each word
// with release, and then stores the buffer's count with release: so it writes a buffer's slot
// again only two buffers later, after it has stored the count of the buffer in between. A producer
// loads the count with acquire, the two words of the slot it names with acquire and the count
// again, and uses the words only if the count is the one it first read. The argument, read by
// read (CAT-FRAME-CLOCK-004):
//
// 1. The count's store is seen before the slot is loaded. The producer's acquire load of a count
//    reads the release store that published it, so the two stores into that buffer's slot,
//    sequenced before it on the audio side, happen before the producer's loads of the slot: each
//    word it loads is that buffer's or a later one's, never an older one's.
// 2. A later word's store is seen before the count is loaded again. A word that is not that
//    buffer's was written two buffers later or after. The producer's acquire load of it reads a
//    release store, and the store of the count of the buffer in between is sequenced before that
//    store on the audio side, so it happens before the producer's second load of the count.
// 3. The second load of the count needs no order. A load of an atomic word takes its value from
//    the last store that happens before it or from a later one, whatever the load's order, so by
//    2 it reads a later count than the first and the words are not used. Nothing is read after it
//    that it would have to carry, so it is relaxed.
//
// So each of the three release stores and the three acquire loads is needed, the count's pair by
// 1 and each word's pair by 2, and a seventh order is not. A later count is the first again only
// after the 2^32 - 2 buffers that bring it round, 66 days of buffers of 64 frames at 48 kHz,
// which no producer's two loads span. On x86-64, where it was tried, no test fails for the six
// orders made relaxed, natively or under the thread sanitizer: every shared word is read and
// written by an atomic operation, so the sanitizer has no plain access to report, and there an
// ordered load or store is the instruction a relaxed one is, which GCC 13 emits in the same order
// either way, so no run of its code can differ. On arm64 the ordered forms are other instructions
// (`ldar` or `ldapr`, and `stlr`), and the battery has not been run there with them relaxed. They
// are held by this argument; what the threaded tests show is in tests/test_frame_clock.cpp.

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
        // and the one after may already be rewriting this one. Relaxed is enough here: a word of
        // that rewrite, loaded with acquire above, brought the count's store before this load.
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
