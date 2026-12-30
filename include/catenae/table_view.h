/// @file table_view.h
/// @brief `table_view<T, N>`: N values a configuration reads and does not own; and `holds_view<T>`.
///
/// A configuration is small and trivially copyable, so a table larger than it may be is held by
/// view: a `table_view<T, N>` is a pointer to `N` values of `const T` in storage that outlives it,
/// a constant, a static or ROM. It is made from an lvalue `std::array<T, N>` or `T[N]`, or
/// explicitly from storage the caller wrote, as a design's `from_spec()` writes it, and never from a
/// temporary, whose overloads are deleted. A `span<const T>` would not serve: a span of const
/// values binds a temporary array, as `std::span` does, so a constructor that took one could not
/// refuse a table that ends before it does. A copy of a type that holds a view refers to storage
/// it does not own, and the compiler cannot see that, so the type's author says it: `holds_view`
/// is false unless specialised, what holds stages composes it from theirs, and a mailbox, whose
/// posted value owns what it refers to, refuses it. A table design is replaced by its table's own
/// words, posted whole and copied by the taker into the storage its design views, or through an
/// `exchange` (`catenae/exchange.h`), which carries such a design, for a stage that
/// answers `settled(state)`, and says when its table is free.
///
/// | Contract  |                                                                                                  |
/// |-----------|--------------------------------------------------------------------------------------------------|
/// | View      | a pointer to `N` values of `const T`: trivially copyable, `constexpr`                            |
/// | Made from | an lvalue `std::array<T, N>` or `T[N]` (implicit), or `span<T, N>` (explicit); never a temporary |
/// | Read      | `operator[]`, checked at audit; `data()`, `size()`, `values()` as a span                         |
/// | Opt-in    | `holds_view<T>`, specialised by a type's author; holders compose it, and a mailbox refuses it    |
///
/// Its requirements, @reqref{CAT-TABLE-VIEW-001} to @reqref{CAT-TABLE-VIEW-003}, are in
/// `requirements/table_view.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_TABLE_VIEW_H
#define CATENAE_TABLE_VIEW_H

#include <array>
#include <cstddef>
#include <type_traits>

#include "catenae/check.h"
#include "catenae/fwd.h"
#include "catenae/namespace.h"
#include "catenae/span.h"

CATENAE_BEGIN_NAMESPACE


/// Whether a copy of a T refers to storage it does not own: false unless its author
/// specialises it. A mailbox refuses such a value, since a posted value owns what it refers
/// to; a table design is replaced by its table's own words, posted whole, or, for a
/// stage that answers `settled(state)`, through an `exchange`.
template <typename T>
struct holds_view : std::false_type {};

/// A const T holds a view when T does, so the trait reads a `constexpr` object through `decltype`.
template <typename T>
struct holds_view<const T> : holds_view<T> {};


/// N values of `const T` that a configuration reads and does not own.
template <typename T, std::size_t N>
class table_view {
    static_assert(!std::is_const<T>::value && !std::is_volatile<T>::value,
                  "catenae: a table_view is of the values' own type; it reads them as const");
    static_assert(N >= 1, "catenae: a table_view views at least one value");

  public:
    using value_type                    = T; ///< what the table holds
    static constexpr std::size_t extent = N; ///< how many

    /// A table in an array that outlives the view: a constant, a static, ROM.
    constexpr table_view(const std::array<T, N>& table) noexcept // implicit, as span's (DEV-012)
    : m_values(table.data()) {}

    /// A temporary table: refused, the view would outlive it.
    table_view(const std::array<T, N>&&) = delete;

    /// A table in a built-in array that outlives the view.
    constexpr table_view(const T (&table)[N]) noexcept // implicit, as span's (DEV-012)
    : m_values(table) {}

    /// A temporary built-in array: refused.
    table_view(const T (&&)[N]) = delete;

    /// Storage the caller wrote, a design's from_spec() among them: writable, so not a temporary.
    explicit constexpr table_view(span<T, N> written) noexcept
    : m_values(written.data()) {}

    /// The value at `i`; past the table is an audit check.
    constexpr const T& operator[](std::size_t i) const noexcept {
        check_audit(i < N, check::index_out_of_range);
        return m_values[i];
    }

    /// The first value.
    constexpr const T* data() const noexcept {
        return m_values;
    }

    /// N.
    static constexpr std::size_t size() noexcept {
        return N;
    }

    /// The table as a span, for a kernel that reads it.
    constexpr span<const T, N> values() const noexcept {
        return span<const T, N>(m_values, N);
    }

  private:
    const T* m_values; // the caller's table
};


template <typename T, std::size_t N>
struct holds_view<table_view<T, N>> : std::true_type {};


CATENAE_END_NAMESPACE

#endif // CATENAE_TABLE_VIEW_H
