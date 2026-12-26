// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/exchange4): the exchange of issue 131 by the answers of
// 2026-12-23 and 24. Not library code: nothing builds on it and nothing is copied from it unread.
// It is written as it would land, but for its namespace: over two of the mailbox's triple buffers,
// which mailbox.patch factors out of catenae/mailbox.h.
//
//   sketch4::exchange<T>         a design that holds a view, from one control thread to one audio
//                                thread, and back which designs are read no more
//   sketch4::exchange_slots<N>   the control thread's record of N tables: which may be written
//
// The rule: the storage a design views, posted as generation g, may be written again only once a
// design posted after g has been taken and every state has settled on it. The audio thread's one
// call, take_into(), says so; the control thread asks by retired(g), or by the slots.
//
// `Count` is how generations are counted: `counted`, 64 bits that never wrap, or `serial<Bits>`, a
// count that wraps, compared by its half range, which the model shows failing (README.md).

#ifndef CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_EXCHANGE4_EXCHANGE4_H
#define CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_EXCHANGE4_EXCHANGE4_H

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <utility>

#include "catenae/check.h"
#include "catenae/detail/triple_buffer.h"
#include "catenae/namespace.h"
#include "catenae/table_view.h"

namespace sketch4 {
    inline namespace CATENAE_CHECKS_NAMESPACE {


        /// Generations in 64 bits. A billion posts a second take 584 years to wrap, so later is
        /// larger. The count is carried in a buffer's slot and is no atomic of its own.
        struct counted {
            using type = std::uint64_t;

            static constexpr type next(type g) noexcept {
                return g + 1u;
            }

            static constexpr bool later(type a, type b) noexcept {
                return a > b;
            }
        };


        /// Generations modulo 2^Bits, later where the difference is under half the range: right
        /// while the two are less than half the range apart, and wrong past it. 0 is the design at
        /// rest alone, so a wrap passes it by.
        template <unsigned Bits = 32>
        struct serial {
            using type = std::uint32_t;

            static constexpr type k_mask =
                Bits >= 32 ? 0xFFFFFFFFu : (type{1} << (Bits % 32u)) - 1u;

            static constexpr type next(type g) noexcept {
                return g == k_mask ? 1u : g + 1u;
            }

            static constexpr bool later(type a, type b) noexcept {
                return a != b && ((a - b) & k_mask) < (type{1} << (Bits - 1u));
            }
        };


        /// Whether a stage answers settled(state) for a state of this type.
        template <typename Stage, typename State, typename = void>
        struct says_settled : std::false_type {};

        template <typename Stage, typename State>
        struct says_settled<
            Stage, State,
            std::void_t<decltype(static_cast<bool>(std::declval<const Stage&>().settled(
                std::declval<const State&>())))>> : std::true_type {};


        struct seam; ///< the checks' way in: what the model steps through a piece at a time


        /// One design that holds a view, from one control thread to one audio thread, the newest
        /// winning and nobody waiting, and back which of the earlier ones are read no more. An
        /// object with a constant constructor, as a mailbox is: all zero is at rest, the design
        /// the stage was made with generation 0 and nothing posted.
        template <typename T, typename Count = counted>
        class exchange {
            static_assert(
                std::is_trivially_copyable<T>::value && std::is_trivially_destructible<T>::value,
                "sketch4: an exchange carries a trivially copyable, trivially destructible design");
            static_assert(
                catenae::holds_view<T>::value,
                "sketch4: an exchange carries a design that holds a view; one that owns all it "
                "refers to goes through a mailbox");
            static_assert(std::atomic<std::uint32_t>::is_always_lock_free,
                          "sketch4: an exchange needs lock-free 32-bit atomic operations");

          public:
            using generation = typename Count::type; ///< which post a design was

            constexpr exchange() noexcept = default;

            // The control thread, and only it.

            /// Posts `design` and returns its generation, the first 1. Never waits. A design not
            /// yet taken is replaced and is never read, though what it views is retired only when
            /// a later one is. With an `exchange_slots`, post through that alone: it cannot count
            /// a table this call posted, and would hand it out while the stage reads it.
            generation post(const T& design) noexcept {
                m_posted = Count::next(m_posted);
                m_designs.post(sent{design, m_posted});
                return m_posted;
            }

            /// Whether what the design posted as `g` views may be written again, or freed: a later
            /// design has been taken and every state has settled on it. Never waits.
            bool retired(generation g) noexcept {
                m_notice.take(
                    [this](const generation& settled_on) noexcept { m_settled_on = settled_on; });
                return Count::later(m_settled_on, g);
            }

            // The audio thread, and only it.

            /// The audio thread's whole part, once a callback between runs: if a design has
            /// arrived it is set on `stage`, and the answer is true. Once every state named says
            /// it reads no other design than the one `stage` holds (`stage.settled(state)`), all
            /// posted before it are retired. Never waits.
            ///
            /// Name every state that runs through `stage`, and no other: one left out may still
            /// read a table this retires, and one that does not run, a voice that is parked, may
            /// never settle, and then no table is free again. Leave such a state out, and reset it
            /// before it runs again. `stage` is the one that runs, not a copy, and holds the design
            /// this exchange set last: while the stream runs nothing else sets its design.
            template <typename Stage, typename... State>
            bool take_into(Stage& stage, const State&... states) noexcept {
                constexpr bool can_be_set = !std::is_const<Stage>::value;
                constexpr bool named      = sizeof...(State) != 0;
                constexpr bool says       = (says_settled<Stage, State>::value && ...);
                static_assert(can_be_set,
                              "sketch4: a design is taken into a stage that can be set, not a "
                              "constant one");
                static_assert(named,
                              "sketch4: name every state that runs through the stage, since each "
                              "may read an earlier design");
                static_assert(says,
                              "sketch4: a stage an exchange serves has settled(state), whether the "
                              "state reads the stage's own design alone; always true where no "
                              "state holds a design");
                if constexpr (can_be_set && named && says) {
                    retire_if_settled(stage, states...);
                    const bool set = set_newest(stage);
                    if (set) { // where the stage steps, the design before is free from here
                        retire_if_settled(stage, states...);
                    }
                    return set;
                }
                else {
                    return false;
                }
            }

            // Neither thread running.

            /// At rest again: nothing posted, and the design the stage holds is generation 0. Only
            /// while neither side runs, and every state settled, or reset too. For a host with a
            /// record of its own: where there are slots, theirs is the one to call.
            void reset() noexcept {
                m_designs.reset();
                m_notice.reset();
                m_posted     = 0u;
                m_settled_on = 0u;
                m_taken      = 0u;
                m_said       = 0u;
            }

          private:
            friend struct seam;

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

            /// If every state reads the stage's design alone, says so of the one last taken.
            template <typename Stage, typename... State>
            void retire_if_settled(const Stage& stage, const State&... states) noexcept {
                if (m_taken != m_said && (stage.settled(states) && ...)) {
                    m_notice.post(m_taken);
                    m_said = m_taken;
                }
            }

            catenae::detail::triple_buffer<carried>    m_designs{}; // to the audio thread
            catenae::detail::triple_buffer<generation> m_notice{};  // back: what it settled on
            generation m_posted     = 0u; // the control thread's: the design last posted
            generation m_settled_on = 0u; // the control thread's: the last notice it has had
            generation m_taken      = 0u; // the audio thread's: the design last set
            generation m_said       = 0u; // the audio thread's: the last notice it sent
        };


        /// The control thread's record of N tables, `slot` 0 to N - 1: which design views which,
        /// so which may be written. Its own; nothing of it is shared. All zero is slot 0 holding
        /// the table of the design the stage was made with, and the others free.
        template <std::size_t N, typename Count = counted>
        class exchange_slots {
            static_assert(N >= 2, "sketch4: an exchange needs two tables: one read, one written");

          public:
            static constexpr std::size_t none = N; ///< `writable_slot()` with every table in use
            static constexpr std::size_t elsewhere = N + 1u; ///< a design that views no slot

            constexpr exchange_slots() noexcept = default;

            /// The lowest slot whose table no design in use views, so it may be written, or
            /// `none`. The slot given stays writable until it is posted, so a host that fills a
            /// table over several turns keeps the number: asked again, with three slots or more or
            /// after a design of no slot, this may give a lower one that has come free since.
            template <typename T>
            std::size_t writable_slot(exchange<T, Count>& designs) noexcept {
                for (std::size_t slot = 0; slot < N; ++slot) {
                    const bool never = m_posted_as[slot] == 0u && slot != m_first;
                    if (never || designs.retired(m_posted_as[slot])) {
                        return slot;
                    }
                }
                return none;
            }

            /// Posts `design`, which views the table of `slot`, or no slot's: `elsewhere`. Every
            /// post goes through here, a design held from before posted again included, with no
            /// `writable_slot()` before it, provided its table has not been written since.
            template <typename T>
            void post(exchange<T, Count>& designs, std::size_t slot, const T& design) noexcept {
                catenae::check_always(slot < N || slot == elsewhere,
                                      catenae::check::argument_out_of_range);
                const auto posted_as = designs.post(design);
                if (slot < N) {
                    m_posted_as[slot] = posted_as;
                }
            }

            /// Neither thread running, and every state settled, or reset too: `designs` at rest
            /// again, and the design the stage holds views the table of `slot`, or `elsewhere`.
            template <typename T>
            void reset(exchange<T, Count>& designs, std::size_t slot) noexcept {
                catenae::check_always(slot < N || slot == elsewhere,
                                      catenae::check::argument_out_of_range);
                designs.reset();
                m_posted_as.fill(0u);
                m_first = slot;
            }

          private:
            friend struct seam;

            std::array<typename Count::type, N> m_posted_as{}; // what each was last posted as
            std::size_t                         m_first = 0u;  // whose table generation 0 views
        };


    } // namespace CATENAE_CHECKS_NAMESPACE
} // namespace sketch4

#endif // CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_EXCHANGE4_EXCHANGE4_H
