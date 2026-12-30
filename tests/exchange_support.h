/// @file exchange_support.h
/// @brief The battery's way into an exchange: its pieces a step at a time, and each side's counts.
//
// Copyright 2026 Timothy Place
//
// `take_into()` is three pieces, and a control thread may run between any two of them, so the model
// steps through the pieces; that `take_into()` is those pieces in that order the model checks from
// every state it reaches.

#ifndef CATENAE_TESTS_EXCHANGE_SUPPORT_H
#define CATENAE_TESTS_EXCHANGE_SUPPORT_H

#include <cstddef>
#include <cstdint>

#include "catenae/exchange.h"

/// What `catenae/exchange.h` names a friend and leaves to the battery to define.
struct catenae::detail::exchange_seam {
    /// The first piece and the third: the states asked, and a notice sent where they have settled.
    template <typename T, typename Stage, typename... State>
    static void ask(exchange<T>& x, const Stage& stage, const State&... states) noexcept {
        x.retire_if_settled(stage, states...);
    }

    /// The second: a design that waits, set.
    template <typename T, typename Stage>
    static bool set(exchange<T>& x, Stage& stage) noexcept {
        return x.set_newest(stage);
    }

    /// What waits in each direction, taken from a copy of an exchange; false where nothing does.
    template <typename T, typename Apply>
    static bool waiting_design(exchange<T>& copy, Apply&& apply) noexcept {
        return copy.m_designs.take([&](const auto& c) noexcept { apply(c.design, c.posted_as); });
    }

    template <typename T, typename Apply>
    static bool waiting_notice(exchange<T>& copy, Apply&& apply) noexcept {
        return copy.m_notice.take([&](const auto& g) noexcept { apply(g); });
    }

    /// Each side's counts.
    template <typename T, typename Visit>
    static void counts(const exchange<T>& x, Visit&& visit) noexcept {
        visit(x.m_posted);
        visit(x.m_settled_on);
        visit(x.m_taken);
        visit(x.m_said);
    }

    template <std::size_t N, typename Visit>
    static void counts(const exchange_slots<N>& s, Visit&& visit) noexcept {
        for (const std::uint64_t g : s.m_posted_as) {
            visit(g);
        }
    }

    /// Whether `writable_slot()` may give `slot`, by the last notice the control thread has had.
    template <typename T, std::size_t N>
    static bool free(const exchange<T>& x, const exchange_slots<N>& s, std::size_t slot) noexcept {
        return (s.m_posted_as[slot] == 0u && slot != s.m_first) || x.m_settled_on > s.m_posted_as[slot];
    }

    /// The slot generation 0 views.
    template <std::size_t N>
    static std::size_t first(const exchange_slots<N>& s) noexcept {
        return s.m_first;
    }

    /// Every count as `g` posts, each taken and settled on, leave it.
    template <typename T>
    static void start_at(exchange<T>& x, std::uint64_t g) noexcept {
        x.reset();
        x.m_posted     = g;
        x.m_settled_on = g;
        x.m_taken      = g;
        x.m_said       = g;
    }
};

#endif // CATENAE_TESTS_EXCHANGE_SUPPORT_H
