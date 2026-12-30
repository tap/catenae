/// @file expected.h
/// @brief `status`, and `expected<T, E>`: a value, or why there is none.
///
/// The library has no exceptions: whatever can fail returns a `status` or an
/// `expected<T, status>`, and only outside the audio path. `expected` has `std::expected`'s
/// interface, which C++17 lacks, with two differences. An access to a value that is not there,
/// or to an error that is not, is a check in every build, never a throw or undefined behaviour.
/// And `value()`, `operator*` and `error()` of an expected about to end give a copy, not a `T&&`,
/// so nothing refers into it once it has gone. It holds trivially destructible types, a design
/// or a status, so it is usable in a constant expression; `expected` and `status` are
/// `[[nodiscard]]`, so a result is not dropped unread. A status is one byte, and its codes keep
/// their numbers: a code is added with a new one. `status_words(status)` is a status in words, for a
/// program to print when its design is refused.
///
/// | Contract  |                                                                                         |
/// |-----------|-----------------------------------------------------------------------------------------|
/// | Interface | `std::expected`'s: `has_value()`, `bool`, `*`, `->`, `value()`, `error()`, `value_or()` |
/// | Errors    | `unexpected<E>`; `status`, one byte, its codes numbered from 1                          |
/// | Differs   | an empty access is a check in every build, never a throw; one about to end gives a copy |
/// | Types     | `T` and `E` trivially destructible (a design, a status), so it is `constexpr`           |
/// | Discard   | `expected` and `status` are `[[nodiscard]]`                                             |
/// | Words     | `status_words(status)`: a code's name and what it means, a string constant, never null  |
///
/// Its requirements, @reqref{CAT-EXPECTED-001} to @reqref{CAT-EXPECTED-008}, are in
/// `requirements/expected.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_EXPECTED_H
#define CATENAE_EXPECTED_H

#include <cstdint>
#include <memory>
#include <type_traits>
#include <utility>

#include "catenae/check.h"
#include "catenae/fwd.h"
#include "catenae/namespace.h"
#include "catenae/table_view.h"

CATENAE_BEGIN_NAMESPACE


/// Why a design could not be made, or a call outside the audio path failed. A design's
/// card names the codes its from_spec() returns; a new code is added by documenting it there.
enum class status : std::uint8_t { // [[nodiscard]], on its first declaration (catenae/fwd.h)
    invalid_argument = 1,          ///< an argument no design can be made from
    out_of_range     = 2,          ///< an argument outside the range the design supports
    unsupported      = 3,          ///< a combination the build, the format or the stage does not provide
    size_mismatch    = 4,          ///< storage of the wrong size or alignment (the C ABI)
};


/// The status in words, for a program to print: its code's name and what it means, a string
/// constant. A byte that is no code's gives "not a status".
constexpr const char* status_words(status why) noexcept {
    switch (why) {
    case status::invalid_argument:
        return "invalid argument: an argument no design can be made from";
    case status::out_of_range:
        return "out of range: an argument outside the range the design supports";
    case status::unsupported:
        return "unsupported: a combination the build, the format or the stage does not provide";
    case status::size_mismatch:
        return "size mismatch: storage of the wrong size or alignment";
    }
    return "not a status";
}


/// The error an expected is made from.
template <typename E>
class unexpected {
  public:
    /// The error `error_value`.
    constexpr explicit unexpected(const E& error_value) noexcept
    : m_error(error_value) {}

    /// The error.
    constexpr const E& error() const noexcept {
        return m_error;
    }

  private:
    E m_error;
};


/// `unexpected(status::out_of_range)` is an `unexpected<status>`.
template <typename E>
unexpected(E) -> unexpected<E>;


/// A `T`, or the `E` that says why there is none.
template <typename T, typename E>
class [[nodiscard]] expected {
    static_assert(std::is_trivially_destructible<T>::value && std::is_trivially_destructible<E>::value,
                  "catenae: an expected holds trivially destructible types (a design, a status)");
    static_assert(!std::is_reference<T>::value && !std::is_same<std::remove_cv_t<T>, void>::value,
                  "catenae: an expected holds an object");

  public:
    using value_type = T; ///< what it holds when it has a value
    using error_type = E; ///< what it holds when it has none

    /// A value.
    constexpr expected(const T& v) noexcept // implicit, as std::expected's (DEV-012)
    : m_value(v)
    , m_has_value(true) {}

    /// An error.
    template <typename G, std::enable_if_t<std::is_convertible<const G&, E>::value, int> = 0>
    constexpr expected(const unexpected<G>& u) noexcept // implicit, as std::expected's (DEV-012)
    : m_error(u.error())
    , m_has_value(false) {}

    /// Whether it holds a value.
    constexpr bool has_value() const noexcept {
        return m_has_value;
    }

    /// Whether it holds a value.
    constexpr explicit operator bool() const noexcept {
        return m_has_value;
    }

    /// The value; a check in every build when there is none.
    constexpr const T& value() const& noexcept {
        check_always(m_has_value, check::expected_empty);
        return m_value;
    }

    /// The value; a check in every build when there is none.
    constexpr T& value() & noexcept {
        check_always(m_has_value, check::expected_empty);
        return m_value;
    }

    /// A copy of the value, from an expected about to end, so nothing refers into it.
    constexpr T value() && noexcept {
        check_always(m_has_value, check::expected_empty);
        return m_value;
    }

    /// The value, as value().
    constexpr const T& operator*() const& noexcept {
        return value();
    }

    /// The value, as value().
    constexpr T& operator*() & noexcept {
        return value();
    }

    /// A copy of the value, as value() of an expected about to end.
    constexpr T operator*() && noexcept {
        check_always(m_has_value, check::expected_empty);
        return m_value;
    }

    /// The value's members, as value().
    constexpr const T* operator->() const noexcept {
        return std::addressof(value());
    }

    /// The value's members, as value().
    constexpr T* operator->() noexcept {
        return std::addressof(value());
    }

    /// Why there is no value; a check in every build when there is one.
    constexpr const E& error() const& noexcept {
        check_always(!m_has_value, check::expected_not_error);
        return m_error;
    }

    /// A copy of why there is no value, from an expected about to end.
    constexpr E error() && noexcept {
        check_always(!m_has_value, check::expected_not_error);
        return m_error;
    }

    /// The value, or `fallback` when there is none.
    template <typename U>
    constexpr T value_or(U&& fallback) const noexcept {
        if (m_has_value) {
            return m_value;
        }
        const T alternative(std::forward<U>(fallback));
        return alternative;
    }

  private:
    union {
        T m_value;
        E m_error;
    };

    bool m_has_value;
};


/// An expected holds a view when its value or its error does.
template <typename T, typename E>
struct holds_view<expected<T, E>> : std::bool_constant<holds_view<T>::value || holds_view<E>::value> {};


CATENAE_END_NAMESPACE

#endif // CATENAE_EXPECTED_H
