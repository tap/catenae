// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/third): the exchange sketch (../exchange/exchange_sketch.h)
// copied, in namespace sketch3, with one member added: take_into(stage, state), the audio thread's
// whole part in one call. Not library code: nothing builds on it and nothing is copied from it
// unread. Everything else is the copy's source, its mutants' hooks among them, line for line:
// `diff ../exchange/exchange_sketch.h exchange_sketch3.h` prints this banner, the guard, the
// namespace and the member.
//
//   sketch3::exchange<T>            the exchange, with take_into()
//   sketch3::exchange_slots<N>      the control thread's bookkeeping, unchanged
//   sketch3::generation_after(a, b) unchanged
//
// The member asks one thing of a stage beside set_design(): settled(state), whether the state
// will read the configuration's design alone. The same call written as a function of the
// namespace over the unchanged exchange is take_into.h.

#ifndef CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_THIRD_EXCHANGE_SKETCH3_H
#define CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_THIRD_EXCHANGE_SKETCH3_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "catenae/mailbox.h"
#include "catenae/namespace.h"
#include "catenae/table_view.h"

#ifndef EXCHANGE_SKETCH_MUTANT
#define EXCHANGE_SKETCH_MUTANT 0
#endif

// The sketch's names carry the check level's word, as an outside library's do
// (docs/contracts/outside.md): the type holds two of catenae's mailboxes.
namespace sketch3 {
    inline namespace CATENAE_CHECKS_NAMESPACE {


        /// Whether generation `a` was posted after generation `b`. Generations count modulo 2^32,
        /// so the answer is right while the two are less than 2^31 posts apart, and false (the
        /// safe answer, "not yet") when they are not.
        constexpr bool generation_after(std::uint32_t a, std::uint32_t b) noexcept {
#if EXCHANGE_SKETCH_MUTANT == 6
            return a > b;
#else
            return a != b && a - b < 0x80000000u;
#endif
        }


        /// One design that holds a view, from one control thread to one audio thread, the newest
        /// winning and nobody waiting, with the acknowledgement that lets the control thread
        /// write the storage of an old one again. An object with a constant constructor, as a
        /// mailbox is: all zero is at rest, generation 0 running and nothing posted.
        template <typename T>
        class exchange {
            static_assert(std::is_trivially_copyable<T>::value && std::is_trivially_destructible<T>::value,
                          "sketch: an exchange carries a trivially copyable, trivially destructible design");
            static_assert(catenae::holds_view<T>::value,
                          "sketch: an exchange carries a design that holds a view; one that owns what it "
                          "refers to goes through a mailbox");

          public:
            constexpr exchange() noexcept = default;

            // The control thread, and only it.

            /// Posts `design` and returns the generation it was posted as: 1, 2 and on, modulo
            /// 2^32. Never waits. A design not yet taken is replaced, and is then never read.
            std::uint32_t post(const T& design) noexcept {
                const std::uint32_t generation = m_posted + 1u;
                m_forward.post(carried{design, generation});
                m_posted = generation;
                return generation;
            }

            /// The generation last posted, 0 before any.
            std::uint32_t posted() const noexcept {
                return m_posted;
            }

            /// The newest generation g the audio thread has said this of: nothing posted before g
            /// is read any more. 0 until it says so of a later one. Never waits.
            std::uint32_t released() noexcept {
                static_cast<void>(
                    m_back.take([this](const std::uint32_t& generation) noexcept { m_released = generation; }));
                return m_released;
            }

            /// Whether the storage of the design posted as `generation` may be written again: a
            /// later generation is released. The rule, with the wrap inside it.
            bool retired(std::uint32_t generation) noexcept {
                return generation_after(released(), generation);
            }

            // The audio thread, and only it.

            /// If a design has arrived since the last take, calls `apply(design)` and returns
            /// true; `taken()` is its generation from before the call to `apply`. Never waits.
            template <typename Apply>
            bool take(Apply&& apply) noexcept {
                return m_forward.take([&](const carried& arrived) noexcept {
#if EXCHANGE_SKETCH_MUTANT == 3
                    m_back.post(arrived.generation);
                    m_acknowledged = arrived.generation;
#endif
                    m_taken = arrived.generation;
                    apply(arrived.design);
#if EXCHANGE_SKETCH_MUTANT == 2
                    m_back.post(m_taken);
                    m_acknowledged = m_taken;
#endif
                });
            }

            /// The generation last taken, 0 before any.
            std::uint32_t taken() const noexcept {
                return m_taken;
            }

            /// Says: nothing posted before the generation last taken is read any more. Called
            /// once the stage has settled on the design last taken: straight after the take
            /// where the stage steps, after its fade where it fades. Never waits, and posts
            /// nothing where it has nothing new to say, so it may be called every callback.
            void release() noexcept {
#if EXCHANGE_SKETCH_MUTANT != 2 && EXCHANGE_SKETCH_MUTANT != 3
                if (m_taken != m_acknowledged) {
                    m_back.post(m_taken);
                    m_acknowledged = m_taken;
                }
#endif
            }

            /// The audio thread's whole part, once a callback, before the stage's run. If `stage`
            /// says its `state` will read the configuration's design alone
            /// (`stage.settled(state)`), says so to the control thread, as release() does; then,
            /// if a design has arrived, sets it (`stage.set_design(design)`) and returns true.
            /// In that order: what is released is the generation taken at an earlier callback,
            /// which the stage has run with since, and never the one this call takes. Never
            /// waits.
            template <typename Stage, typename State>
            bool take_into(Stage& stage, const State& state) noexcept {
                if (stage.settled(state)) {
                    release();
                }
                return take([&stage](const T& arrived) noexcept { stage.set_design(arrived); });
            }

            // Neither thread running.

            /// At rest again: nothing posted, and the design the stage holds now is generation 0.
            /// Only while neither side runs, and with the control side's bookkeeping reset too.
            void reset() noexcept {
                reset_at(0u);
            }

            /// The sketch's seam for the wrap: at rest, the design the stage holds generation
            /// `first`. A library's battery would need this or 2^32 posts.
            void reset_at(std::uint32_t first) noexcept {
                m_forward.reset();
                m_back.reset();
                m_posted       = first;
                m_released     = first;
                m_taken        = first;
                m_acknowledged = first;
            }

          private:
            /// What the first mailbox carries. It holds a view and does not say so, which is
            /// what a mailbox refuses of a `T` that does (CAT-MAILBOX-004, and the limit
            /// CAT-MAILBOX-005): the exchange is the acknowledgement that makes it sound.
            struct carried {
                T             design;
                std::uint32_t generation;
            };

            catenae::mailbox<carried>       m_forward{};         // the design and its generation, to the audio thread
            catenae::mailbox<std::uint32_t> m_back{};            // the generation released, to the control thread
            std::uint32_t                   m_posted       = 0u; // the control thread's: the generation last posted
            std::uint32_t                   m_released     = 0u; // the control thread's: the last acknowledgement seen
            std::uint32_t                   m_taken        = 0u; // the audio thread's: the generation last taken
            std::uint32_t                   m_acknowledged = 0u; // the audio thread's: the generation last released
        };


        /// The control thread's bookkeeping for N slots of storage, each a table a design views:
        /// which generation each was posted as, and which may be written. The control thread's
        /// own; nothing of it is shared. All zero is slot 0 holding generation 0's table, the
        /// design the stage was built with, and the others free.
        template <std::size_t N>
        class exchange_slots {
            static_assert(N >= 2 && N <= 32, "sketch: 2 to 32 slots");

          public:
            static constexpr std::size_t none = N; ///< what `free_slot` and `acquire` give when no slot is free

            constexpr exchange_slots() noexcept = default;

            /// The design the stage holds, generation `generation`, views slot `slot`, and every
            /// other slot is free. Before either side runs, or with the exchange's reset.
            void first_is(std::size_t slot, std::uint32_t generation = 0u) noexcept {
                m_generation.fill(0u);
                m_generation[slot] = generation;
                m_busy             = (std::uint32_t{1} << slot) ^ 1u;
            }

            /// The design the stage holds views storage that is no slot's (a constant, ROM): every
            /// slot is free.
            void first_is_elsewhere() noexcept {
                m_generation.fill(0u);
                m_busy = 1u;
            }

            /// A slot whose storage may be written, the lowest, or `none`. `released` is what the
            /// exchange's `released()` gave. A slot posted before `released` is free from here on.
            std::size_t free_slot(std::uint32_t released) noexcept {
                for (std::size_t slot = 0; slot < N; ++slot) {
#if EXCHANGE_SKETCH_MUTANT == 1
                    const bool passed = !generation_after(m_generation[slot], released);
#else
                    const bool passed = generation_after(released, m_generation[slot]);
#endif
                    if (busy(slot) && passed) {
                        m_busy ^= std::uint32_t{1} << slot;
                    }
                }
#if EXCHANGE_SKETCH_MUTANT == 7
                const std::size_t scanned = N - 1;
#else
                const std::size_t scanned = N;
#endif
                for (std::size_t slot = 0; slot < scanned; ++slot) {
                    if (!busy(slot)) {
                        return slot;
                    }
                }
                return none;
            }

            /// The design that views `slot` was posted as `generation`: the slot is not free until
            /// a later generation is released.
            void posted(std::size_t slot, std::uint32_t generation) noexcept {
                m_generation[slot] = generation;
                if (!busy(slot)) {
                    m_busy ^= std::uint32_t{1} << slot;
                }
            }

            /// `free_slot` with the exchange asked for its acknowledgement first.
            template <typename T>
            std::size_t acquire(exchange<T>& through) noexcept {
                return free_slot(through.released());
            }

            /// Posts `design`, which views `slot`, and records the slot against its generation.
            template <typename T>
            std::uint32_t post(exchange<T>& through, std::size_t slot, const T& design) noexcept {
#if EXCHANGE_SKETCH_MUTANT == 5
                posted(slot, through.posted());
                return through.post(design);
#else
                const std::uint32_t generation = through.post(design);
                posted(slot, generation);
                return generation;
#endif
            }

            /// The generation `slot` was last posted as; what a free slot's says is of no use.
            std::uint32_t generation_of(std::size_t slot) const noexcept {
                return m_generation[slot];
            }

          private:
            /// Slot 0's bit is stored inverted, so that all zero is slot 0 holding generation 0.
            bool busy(std::size_t slot) const noexcept {
                return (((m_busy ^ 1u) >> slot) & 1u) != 0u;
            }

            std::array<std::uint32_t, N> m_generation{}; // what each slot was last posted as
            std::uint32_t                m_busy = 0u;    // a bit a slot, slot 0's inverted
        };


    } // namespace CATENAE_CHECKS_NAMESPACE
} // namespace sketch3

#endif // CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_THIRD_EXCHANGE_SKETCH3_H
