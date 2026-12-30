/// @file exchange.h
/// @brief `exchange<T>`: a design that views a table handed to the audio thread, and its table given back.
///
/// A design that views a table (`holds_view<T>`) cannot go through a `mailbox`: the audio thread may
/// still be reading the table of the design before. An `exchange<T>` hands such a design from one
/// control thread to one audio thread, the newest winning and nobody waiting, and answers the one
/// question that leaves: whether a table may be written again. The rule is that the storage the
/// design posted as generation g views may be written once a design posted after g has been taken
/// and every state that runs through the stage has *settled* on it, which means that it will read
/// no design but the one the stage holds. The stage says so of each state, by `settled(state)`.
///
/// The audio thread's whole part is one call between runs, `take_into(stage, states...)`. The control
/// thread posts, and an `exchange_slots<N>` keeps its record of N tables: `writable_slot()` gives one
/// no design in use views, or `none`, and `post()` records which table a design views. Two tables are
/// enough. It is two of the mailbox's triple buffers, a design with its generation one way and a
/// generation the other. It assumes that every state that runs is named in the call and runs on its
/// thread, that the stage named is the one that runs, and that every post goes through the slots
/// where there are slots: it cannot see that one does not.
///
/// | Contract |                                                                                          |
/// |----------|------------------------------------------------------------------------------------------|
/// | Design   | `T`, trivially copyable and trivially destructible, that holds a view                    |
/// | Stage    | not constant; `set_design(T)` and `settled(state)`                                       |
/// | Sides    | one control thread, one audio thread; an interrupt handler counts as a thread            |
/// | Storage  | six slots, two atomic words and four counts; all zero at rest, `.bss` when static        |
/// | Waits    | never: a post replaces a design never taken; `writable_slot()` with none free is `none`  |
/// | Tables   | the caller's, two or more; one is given only while no design in use views it             |
/// | Checks   | a slot that is none of the caller's, in every build (`check::argument_out_of_range`)     |
/// | Limits   | a stage that fades takes a design every second call where a call is a hop or more, with  |
/// |          | two tables; the exchange's own `reset()` beside slots; a use outside what it assumes     |
///
/// Its requirements, @reqref{CAT-EXCHANGE-001} to @reqref{CAT-EXCHANGE-013}, are in
/// `requirements/exchange.sdoc`, its limits @reqref{CAT-EXCHANGE-011} to @reqref{CAT-EXCHANGE-013}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_EXCHANGE_H
#define CATENAE_EXCHANGE_H

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <utility>

#include "catenae/check.h"
#include "catenae/detail/detector.h"
#include "catenae/detail/settled.h"
#include "catenae/detail/triple_buffer.h"
#include "catenae/fwd.h"
#include "catenae/namespace.h"
#include "catenae/table_view.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// The battery's way in, which it defines and the library does not: a model of every
    /// interleaving steps through the audio thread's one call a piece at a time.
    struct exchange_seam;

    template <typename Stage, typename T>
    using takes_design_op = decltype(std::declval<Stage&>().set_design(std::declval<const T&>()));

} // namespace detail


/// One design that holds a view, from one control thread to one audio thread, the newest winning
/// and nobody waiting; and back, which of those before it are read no more. At rest the design the
/// stage was made with is generation 0, and nothing is posted.
template <typename T>
class exchange {
    static_assert(std::is_trivially_copyable<T>::value && std::is_trivially_destructible<T>::value,
                  "catenae: an exchange carries a trivially copyable, trivially destructible design");
    static_assert(holds_view<T>::value,
                  "catenae: an exchange carries a design that holds a view; one that owns what it refers to goes "
                  "through a mailbox");
    static_assert(std::atomic<std::uint32_t>::is_always_lock_free,
                  "catenae: an exchange needs lock-free 32-bit atomic operations");

  public:
    /// Which post a design was: the first is 1. At a billion posts a second 64 bits last 584
    /// years, so a later post is a larger number.
    using generation = std::uint64_t;

    /// At rest: a constant constructor, so a static exchange is in .bss with no start-up code.
    constexpr exchange() noexcept = default;

    /// The control thread, and only it. Posts `design` and returns its generation. Never waits. A
    /// design not yet taken is replaced and never read; its table is retired as any other is, once
    /// a later design is settled on. Where there is an `exchange_slots`, post through that alone.
    generation post(const T& design) noexcept {
        ++m_posted;
        m_designs.post(sent{design, m_posted});
        return m_posted;
    }

    /// The control thread, and only it. Whether the storage the design posted as `g` views may be
    /// written again, or freed, unless a design posted later views it too. Never waits.
    bool retired(generation g) noexcept {
        m_notice.take([this](const generation& settled_on) noexcept { m_settled_on = settled_on; });
        return m_settled_on > g;
    }

    /// The audio thread, and only it, between runs. If a design waits, sets it on `stage` and
    /// returns true. Where every state named has settled on the design `stage` holds, retires all
    /// posted before it, asked again once a design is set. Never waits.
    ///
    /// Name every state that runs through `stage`, on this thread, and no other: a state left out
    /// may still read a table this retires, and one that does not run may never settle. `stage` is
    /// the one that runs, not a copy, and nothing else sets its design while the stream runs.
    template <typename Stage, typename... State>
    bool take_into(Stage& stage, const State&... states) noexcept {
        constexpr bool can_be_set = !std::is_const<Stage>::value;
        constexpr bool takes      = !can_be_set || detail::k_is_detected<detail::takes_design_op, Stage, T>;
        constexpr bool named      = sizeof...(State) != 0;
        constexpr bool says       = (detail::k_says_settled<Stage, State> && ...);
        static_assert(can_be_set, "catenae: an exchange sets the stage's design, so the stage is not constant");
        static_assert(takes, "catenae: the stage an exchange serves has set_design() of the design it carries");
        static_assert(named, "catenae: an exchange is told every state that runs through the stage, since each may "
                             "still read an earlier design");
        static_assert(says, "catenae: the stage an exchange serves has settled(state), whether the state reads the "
                            "stage's own design alone; always true where no state holds a design");
        if constexpr (can_be_set && takes && named && says) {
            retire_if_settled(stage, states...);
            const bool set = set_newest(stage);
            if (set) { // a stage no state of which holds a design is done with the one before
                retire_if_settled(stage, states...);
            }
            return set;
        }
        else {
            return false;
        }
    }

    /// At rest again, the design the stage holds generation 0; a design that waited is lost. Only
    /// while neither side runs, and with every state settled, or reset too. It is for a host that
    /// keeps its own record by `retired()`: where there are slots, theirs is the one to call.
    void reset() noexcept {
        m_designs.reset();
        m_notice.reset();
        m_posted     = 0u;
        m_settled_on = 0u;
        m_taken      = 0u;
        m_said       = 0u;
    }

  private:
    friend struct detail::exchange_seam;

    /// A post, made in its slot as `carried`, so the design is copied once.
    struct sent {
        const T&   design;
        generation posted_as;
    };

    struct carried {
        explicit carried(const sent& from) noexcept
        : design(from.design)
        , posted_as(from.posted_as) {}

        T          design;
        generation posted_as;
    };

    /// If a design waits, it becomes the stage's.
    template <typename Stage>
    bool set_newest(Stage& stage) noexcept {
        return m_designs.take([this, &stage](const carried& arrived) noexcept {
            stage.set_design(arrived.design);
            m_taken = arrived.posted_as;
        });
    }

    /// If every state reads the stage's design alone, says so, once, of the one last taken.
    template <typename Stage, typename... State>
    void retire_if_settled(const Stage& stage, const State&... states) noexcept {
        if (m_taken != m_said && (stage.settled(states) && ...)) {
            m_notice.post(m_taken);
            m_said = m_taken;
        }
    }

    detail::triple_buffer<carried>    m_designs{};       // to the audio thread
    detail::triple_buffer<generation> m_notice{};        // back: what every state has settled on
    generation                        m_posted     = 0u; // the control thread's: the last post
    generation                        m_settled_on = 0u; // the control thread's: the last notice it has had
    generation                        m_taken      = 0u; // the audio thread's: the design last set
    generation                        m_said       = 0u; // the audio thread's: the last notice it sent
};


/// The control thread's record of the N tables its designs are made in, `slot` 0 to N - 1: which
/// may be written. Nothing of it is shared. All zero is slot 0 holding the table of the design the
/// stage was made with, and the others free.
template <std::size_t N>
class exchange_slots {
    static_assert(N >= 2, "catenae: an exchange needs two tables, one to read and one to write");

  public:
    static constexpr std::size_t none      = N;      ///< what `writable_slot()` gives with every table in use
    static constexpr std::size_t elsewhere = N + 1u; ///< the slot of a design that views none of the N

    /// At rest: a constant constructor, so a static one is in .bss with no start-up code.
    constexpr exchange_slots() noexcept = default;

    /// The lowest slot never posted, or whose last design is retired, so its table may be written; or
    /// `none`. The
    /// slot given stays writable until it is posted, so a table may be filled over several turns.
    /// Keep its number: asked again, this may give a lower slot that has come free since.
    template <typename T>
    std::size_t writable_slot(exchange<T>& designs) noexcept {
        for (std::size_t slot = 0; slot < N; ++slot) {
            const bool never_used = m_posted_as[slot] == 0u && slot != m_first;
            if (never_used || designs.retired(m_posted_as[slot])) {
                return slot;
            }
        }
        return none;
    }

    /// Posts `design`, which views the table of `slot`, or none of them: `elsewhere`. A design
    /// held from before may be posted again with no `writable_slot()` ahead of it, provided its
    /// table has not been written since. A slot that is neither is `check::argument_out_of_range`.
    template <typename T>
    void post(exchange<T>& designs, std::size_t slot, const T& design) noexcept {
        check_always(slot < N || slot == elsewhere, check::argument_out_of_range);
        const typename exchange<T>::generation posted_as = designs.post(design);
        if (slot < N) {
            m_posted_as[slot] = posted_as;
        }
    }

    /// `designs` and this at rest again: the design the stage holds views the table of `slot`, or
    /// `elsewhere`. Only while neither side runs, and with every state settled, or reset too. A host
    /// whose first design does not view slot 0 says so by this, before the audio thread runs.
    template <typename T>
    void reset(exchange<T>& designs, std::size_t slot) noexcept {
        check_always(slot < N || slot == elsewhere, check::argument_out_of_range);
        designs.reset();
        m_posted_as.fill(0u);
        m_first = slot;
    }

  private:
    friend struct detail::exchange_seam;

    std::array<std::uint64_t, N> m_posted_as{}; // the generation each slot was last posted as
    std::size_t                  m_first = 0u;  // the slot generation 0 views
};


CATENAE_END_NAMESPACE

#endif // CATENAE_EXCHANGE_H
