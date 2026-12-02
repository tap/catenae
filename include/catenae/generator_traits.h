/// @file generator_traits.h
/// @brief What a generator declares, read and checked: `generator_traits<T>`, `is_generator<T>`
/// (D55).
///
/// | Contract  |                                                                                |
/// |-----------|--------------------------------------------------------------------------------|
/// | Members   | the table of PLAN.md section 6.4; the generator contract page                  |
/// | Writes    | an output port, and reads nothing; `emit<Ch, Generator>` and                   |
/// |           | `inject<Ch, Generator>` put one in a chain                                     |
/// | Frames    | exactly the frames asked for, any number, every call: it has no ratio, no      |
/// |           | latency and no tail, since nothing arrives for it to trail                     |
/// | Rest      | as a stage's: `reset(state&) const noexcept` or `rests_at_zero = true`, exactly one |
/// | Rationale | D55, D34, D49                                                                  |
///
/// The requirements are on the generator contract's page, CAT-GENERATOR-001 onwards.
// Copyright 2026 Timothy Place and the catenae contributors
#ifndef CATENAE_GENERATOR_TRAITS_H
#define CATENAE_GENERATOR_TRAITS_H

#include <type_traits>
#include <utility>

#include "catenae/detail/abi.h"
#include "catenae/detail/detect.h"
#include "catenae/port.h"
#include "catenae/stage_traits.h"

namespace catenae {
    inline namespace CATENAE_ABI {

        /// Whether a type is a generator; its author specialises it.
        template <typename T>
        struct is_generator : std::false_type {};

        namespace detail {
            template <typename T, typename S, typename O>
            using generate_op =
                std::enable_if_t<noexcept(std::declval<const T&>().generate(std::declval<S&>(), std::declval<O>())),
                                 decltype(std::declval<const T&>().generate(std::declval<S&>(), std::declval<O>()))>;
        } // namespace detail

        /// @brief A generator's contract, read through its members and checked when instantiated.
        template <typename T>
        struct generator_traits {
            using output_port = detail::detected_t<detail::output_port_op, T>; ///< what it writes
            using state       = detail::detected_t<detail::state_op, T>;       ///< what one instance remembers

          private:
            static constexpr bool k_state = detail::k_is_detected<detail::state_op, T>;
            // Both ways to rest are looked for, so that exactly one is declared (DEV-014).
            static constexpr bool k_has_reset = detail::k_is_detected_exact<void, detail::reset_op, T, state>;
            static constexpr bool k_declares_rest =
                detail::k_is_detected_exact<const bool, detail::rests_at_zero_op, T>;

          public:
            static_assert(std::is_class<T>::value, "catenae: a generator is a class: its configuration");
            static_assert(detail::k_is_detected<detail::output_port_op, T> && is_port<output_port>::value,
                          "catenae: a generator declares output_port, the port type it writes");
            static_assert(!detail::k_is_detected<detail::input_port_op, T>,
                          "catenae: a generator has no input port: emit<Ch, Generator> clocks it in a chain");
            static_assert(k_state, "catenae: a generator declares state, the plain aggregate one instance remembers");
            static_assert(!k_state || detail::k_is_plain_storage<state>,
                          "catenae: a generator's state is a plain aggregate: trivially copyable, standard-layout, "
                          "with no constructor and no default member initialisers");
            static_assert(!k_state
                              || (k_has_reset != k_declares_rest
                                  && (!k_declares_rest || detail::rests_at_zero_of<T>::value)),
                          "catenae: a generator writes reset(state&) const noexcept, or declares rests_at_zero = "
                          "true: exactly one");
            static_assert(!(k_state && is_port<output_port>::value)
                              || detail::k_is_detected_exact<void, detail::generate_op, T, state,
                                                             typename output_port::output_view>,
                          "catenae: a generator declares void generate(state&, output_view) const noexcept");
            static_assert(std::is_trivially_copyable<T>::value,
                          "catenae: a generator's configuration is trivially copyable");
            static_assert(sizeof(T) <= max_configuration_bytes,
                          "catenae: a generator's configuration is at most 512 bytes; a table is held by view (D54)");

            static constexpr bool rests_at_zero = k_declares_rest; ///< D49
            /// Whether the generator's author opted it in.
            static constexpr bool opted_in = is_generator<T>::value;
        };

    } // namespace CATENAE_ABI
} // namespace catenae

#endif // CATENAE_GENERATOR_TRAITS_H
