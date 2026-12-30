/// @file mailbox.h
/// @brief `mailbox<T>`: one value from one thread to one other, the newest winning and nobody waiting.
///
/// A `mailbox<T>` carries a value from a poster thread to a taker thread: a design to the audio
/// thread, a reading from it. It is a triple buffer: each side owns a slot and swaps it with the
/// one in the middle through one atomic word, so a value is never read while it is written and
/// neither side waits. It assumes one thread on each side, an interrupt handler counting as one,
/// and a posted value that owns everything it refers to. A `T` that says it holds a view
/// (`holds_view<T>`, a table design) does not compile. A table design is replaced in one of two ways:
/// a type that owns the table's words crosses here whole, and the taker copies it into storage of its
/// own that its design views, which it writes between calls; or the table stays where it was written and
/// the design that views it crosses through an `exchange` (`catenae/exchange.h`), which says when the
/// table may be written again, where the stage answers `settled(state)`.
///
/// | Contract |                                                                              |
/// |----------|------------------------------------------------------------------------------|
/// | Value    | `T`, trivially copyable and trivially destructible, owning all it refers to  |
/// | Sides    | one poster thread, one taker thread; an interrupt handler counts as a thread |
/// | Storage  | three slots of `T` and one atomic word; starts empty, `.bss` when static     |
/// | Waits    | never: a post replaces a value never taken, a take finds a value or nothing  |
/// | Limits   | a value that refers to storage it does not own and does not say so           |
///
/// Its requirements, @reqref{CAT-MAILBOX-001} to @reqref{CAT-MAILBOX-005}, are in
/// `requirements/mailbox.sdoc`, its limit @reqref{CAT-MAILBOX-005}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_MAILBOX_H
#define CATENAE_MAILBOX_H

#include <atomic>
#include <cstdint>
#include <type_traits>
#include <utility>

#include "catenae/detail/triple_buffer.h"
#include "catenae/fwd.h"
#include "catenae/namespace.h"
#include "catenae/table_view.h"

CATENAE_BEGIN_NAMESPACE


/// One value handed from one thread to one other: the newest wins, nobody waits.
template <typename T>
class mailbox {
    static_assert(std::is_trivially_copyable<T>::value && std::is_trivially_destructible<T>::value,
                  "catenae: a mailbox carries a trivially copyable, trivially destructible value");
    static_assert(!holds_view<T>::value,
                  "catenae: a mailbox carries a value that owns what it refers to, not one that holds a "
                  "view; post the table's own words, for the taker to copy into the storage its design views, or "
                  "where its stage has settled(state) hand the design over through an exchange (catenae/exchange.h)");
    static_assert(std::atomic<std::uint32_t>::is_always_lock_free,
                  "catenae: a mailbox needs lock-free 32-bit atomic operations (PLAN.md section 6.1)");

  public:
    /// Empty: a constant constructor, so a static mailbox is in .bss with no start-up code.
    constexpr mailbox() noexcept = default;

    /// The posting thread, and only it. Never waits; a value not yet taken is replaced. The
    /// value begins its lifetime in a slot by placement new, and a take reads it through
    /// `std::launder` (DEV-013, CAT-MAILBOX-003).
    void post(const T& value) noexcept {
        m_buffer.post(value);
    }

    /// The taking thread, and only it. If a value has arrived since the last take, calls
    /// `apply(value)` and returns true; otherwise returns false. Never waits.
    template <typename Apply>
    bool take(Apply&& apply) noexcept {
        return m_buffer.take(std::forward<Apply>(apply));
    }

    /// Empty again. Only while neither side runs.
    void reset() noexcept {
        m_buffer.reset();
    }

  private:
    detail::triple_buffer<T> m_buffer{}; // three values' room and three words
};


CATENAE_END_NAMESPACE

#endif // CATENAE_MAILBOX_H
