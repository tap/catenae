// Copyright 2026 Timothy Place

/// @file multiband_class.h
/// @brief The multiband spelled as a class with a deduction guide, `multiband_class{x, a, b, c}`: the
/// other way to write it, here to be measured against `multiband_of(x, a, b, c)` (README.md).
///
/// Throwaway (docs/sketches/multiband). It derives from a chain's body as `oversample` does, so it is a
/// chain in every way but one: it is a type of its own, which `|` holds whole and does not flatten.

#ifndef SKETCH_HOLDER_MULTIBAND_CLASS_H
#define SKETCH_HOLDER_MULTIBAND_CLASS_H

#include "sketch/multiband.h"

namespace holder_test {

    template <typename Crossover, typename... Stages>
    using multiband_body = catenae::chain_body<
        catenae::default_chunk, Crossover,
        typename sketch::detail::multiband_parts<catenae::align::by_type, Crossover, Stages...>::holder_type,
        typename sketch::detail::multiband_parts<catenae::align::by_type, Crossover, Stages...>::sum_type>;

    template <typename Crossover, typename... Stages>
    class multiband_class : public multiband_body<Crossover, Stages...> {
        using parts = sketch::detail::multiband_parts<catenae::align::by_type, Crossover, Stages...>;
        using body  = multiband_body<Crossover, Stages...>;

      public:
        explicit constexpr multiband_class(const Crossover& crossover, const Stages&... stages) noexcept
        : body(crossover, typename parts::holder_type(stages...), typename parts::sum_type{}) {}

        /// A band by position, type or name, without the holder between.
        template <typename T>
        constexpr auto& band() noexcept {
            return catenae::stage<T>(catenae::stage<1>(*this));
        }

        template <std::size_t I>
        constexpr auto& band() noexcept {
            return catenae::stage<I>(catenae::stage<1>(*this));
        }
    };

    template <typename Crossover, typename... Stages>
    multiband_class(Crossover, Stages...) -> multiband_class<Crossover, Stages...>;

} // namespace holder_test

namespace catenae {

    template <typename... Ts>
    struct is_stage<holder_test::multiband_class<Ts...>> : std::true_type {};

    template <typename... Ts>
    struct is_chain<holder_test::multiband_class<Ts...>> : std::true_type {};

    template <typename... Ts>
    struct holds_view<holder_test::multiband_class<Ts...>>
    : std::integral_constant<bool, (holds_view<Ts>::value || ...)> {};

} // namespace catenae

#endif // SKETCH_HOLDER_MULTIBAND_CLASS_H
