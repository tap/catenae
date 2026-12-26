// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/exchange4): the checks' way into exchange4.h. The audio
// thread's one call is three pieces, and a control thread may run between any two of them, so the
// model steps through the pieces; take_into() is those pieces in that order, which the model
// checks from every state. And the counts of each side, for the model's key.

#ifndef CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_EXCHANGE4_SEAM4_H
#define CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_EXCHANGE4_SEAM4_H

#include <cstddef>

#include "exchange4.h"

struct sketch4::seam {
    template <typename X, typename Stage, typename... State>
    static void ask(X& x, const Stage& stage, const State&... states) noexcept {
        x.retire_if_settled(stage, states...);
    }

    template <typename X, typename Stage>
    static bool set(X& x, Stage& stage) noexcept {
        return x.set_newest(stage);
    }

    /// What waits in each direction, read of a copy of `x`; false where nothing does.
    template <typename X, typename Apply>
    static bool waiting_design(X& copy, Apply&& apply) noexcept {
        return copy.m_designs.take([&](const auto& c) noexcept { apply(c.design, c.posted_as); });
    }

    template <typename X, typename Apply>
    static bool waiting_notice(X& copy, Apply&& apply) noexcept {
        return copy.m_notice.take([&](const auto& g) noexcept { apply(g); });
    }

    template <typename X, typename Visit>
    static void words(const X& x, Visit&& visit) noexcept {
        visit(x.m_posted);
        visit(x.m_settled_on);
        visit(x.m_taken);
        visit(x.m_said);
    }

    template <typename Slots, typename Visit>
    static void slot_words(const Slots& s, Visit&& visit) noexcept {
        for (const auto g : s.m_posted_as) {
            visit(g);
        }
    }

    template <typename Slots>
    static std::size_t first(const Slots& s) noexcept {
        return s.m_first;
    }

    /// Both sides' counts started at `g`, a count that wraps set just short of its wrap.
    template <typename X, typename G>
    static void start_at(X& x, G g) noexcept {
        x.reset();
        x.m_posted     = g;
        x.m_settled_on = g;
        x.m_taken      = g;
        x.m_said       = g;
    }

    template <typename Slots, typename G>
    static void hold_at(Slots& s, std::size_t slot, G g) noexcept {
        s.m_posted_as[slot] = g;
    }
};

#endif // CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_EXCHANGE4_SEAM4_H
