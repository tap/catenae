/// @file generator_traits.h
/// @brief What a generator declares, read and checked: `generator_traits<T>` and `is_generator<T>`.
///
/// A generator writes a signal and reads no audio: a tone, a noise, a click. Like a stage it is a
/// configuration, a small constant, and a state, plain storage; unlike a stage it has no input
/// port, so nothing arrives for it to trail, and it writes exactly the frames it is asked for. It
/// may take controls, as a stage may: it lists their ports in `controls`, each of a unit of its
/// own, and then has two forms, `generate` with each control's view after `out` and
/// `generate_held` with every control held, and no `generate` of two arguments.
/// `generator_traits<T>` reads the members of the generator contract, which its page documents
/// once, and checks each when it is instantiated, with one `static_assert` for each that is
/// missing or ill-typed; one that declares an input port fails too, a control port not being one.
/// A generator opts in by specialising `is_generator<T>`. `emit<Ch, Generator>` and
/// `overlay<Ch, Generator>` put one in a chain, and carry its controls.
///
/// | Contract |                                                                                        |
/// |----------|----------------------------------------------------------------------------------------|
/// | Members  | the generator contract's table, on its page (`docs/contracts/generator.md`)            |
/// | Writes   | an output port, and reads no audio; `emit` and `overlay` put one in a chain            |
/// | Controls | `controls`, a list of control ports; `generate` with their views, and `generate_held`  |
/// | Frames   | exactly the frames asked for, any number, every call: no ratio, no latency and no tail |
/// | Rest     | as a stage's: `reset(state&) const noexcept` or `rests_at_zero = true`, exactly one    |
/// | Size     | a configuration is trivially copyable, and at most 512 bytes                           |
///
/// Its requirements, @reqref{CAT-GENERATOR-001} to @reqref{CAT-GENERATOR-006}, are in
/// `requirements/generator.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_GENERATOR_TRAITS_H
#define CATENAE_GENERATOR_TRAITS_H

#include <type_traits>
#include <utility>

#include "catenae/detail/detector.h"
#include "catenae/namespace.h"
#include "catenae/port.h"
#include "catenae/stage_traits.h"

CATENAE_BEGIN_NAMESPACE


/// Whether a type is a generator; its author specialises it.
template <typename T>
struct is_generator : std::false_type {};


namespace detail {

    template <typename T, typename S, typename O>
    using generate_op =
        std::enable_if_t<noexcept(std::declval<const T&>().generate(std::declval<S&>(), std::declval<O>())),
                         decltype(std::declval<const T&>().generate(std::declval<S&>(), std::declval<O>()))>;

    /// A generate that takes the controls after `out`.
    template <typename T, typename S, typename O, typename... C>
    using generate_with_op = std::enable_if_t<
        noexcept(std::declval<const T&>().generate(std::declval<S&>(), std::declval<O>(), std::declval<C>()...)),
        decltype(std::declval<const T&>().generate(std::declval<S&>(), std::declval<O>(), std::declval<C>()...))>;

    /// The held form.
    template <typename T, typename S, typename O>
    using generate_held_op =
        std::enable_if_t<noexcept(std::declval<const T&>().generate_held(std::declval<S&>(), std::declval<O>())),
                         decltype(std::declval<const T&>().generate_held(std::declval<S&>(), std::declval<O>()))>;

    /// Any generate of two arguments, noexcept or not: what a generator with controls has none of.
    template <typename T, typename S, typename O>
    using generate_of_two_op = decltype(std::declval<const T&>().generate(std::declval<S&>(), std::declval<O>()));

    /// What a generator's `controls` is: a list of its control ports, or not one; and the list
    /// the traits publish for it, none where it is not one.
    template <typename Declared>
    struct generator_controls {
        static constexpr bool k_list = false;
        using type                   = control_list<>;
    };

    template <typename... P>
    struct generator_controls<control_list<P...>> {
        static constexpr bool k_list = (is_control_port<P>::value && ...);
        using type                   = std::conditional_t<k_list, control_list<P...>, control_list<>>;
    };

    /// The control ports a generator declares, read without the rest of its contract: what
    /// chooses the base of the stage that holds it, so that a type that is not a generator still
    /// reaches that stage's own refusal.
    template <typename T>
    using generator_controls_t =
        typename generator_controls<typename detector<control_list<>, void, controls_op, T>::type>::type;

    /// Whether a generator's generate takes its list's controls, each as its port's view.
    template <typename T, typename S, typename O, typename List>
    struct generates_with : std::false_type {};

    template <typename T, typename S, typename O, typename... P>
    struct generates_with<T, S, O, control_list<P...>>
    : std::bool_constant<k_is_detected_exact<void, generate_with_op, T, S, O, typename P::input_view...>> {};

    /// Whether no two of a generator's control ports are of one unit.
    template <typename List>
    struct port_units_differ : std::true_type {};

    template <typename P0, typename... P>
    struct port_units_differ<control_list<P0, P...>>
    : std::bool_constant<(!std::is_same<typename P0::unit_type, typename P::unit_type>::value && ...)
                         && port_units_differ<control_list<P...>>::value> {};

} // namespace detail


/// A generator's contract, read through its members and checked when instantiated.
template <typename T>
struct generator_traits {
    using output_port = detail::detected_t<detail::output_port_op, T>; ///< what it writes
    using state       = detail::detected_t<detail::state_op, T>;       ///< what one instance remembers

  private:
    using declared_controls = typename detail::detector<control_list<>, void, detail::controls_op, T>::type;
    using listing           = detail::generator_controls<declared_controls>;

  public:
    /// The control ports it declares, in the order `generate` takes their views; none where it
    /// has no `controls` member.
    using controls = typename listing::type;

    /// Whether it takes a control.
    static constexpr bool has_controls = controls::size != 0;

  private:
    static constexpr bool k_state = detail::k_is_detected<detail::state_op, T>;
    static constexpr bool k_forms = k_state && is_port<output_port>::value; // its forms can be asked for
    // Both ways to rest are looked for, so that exactly one is declared (DEV-014).
    static constexpr bool k_has_reset     = detail::k_is_detected_exact<void, detail::reset_op, T, state>;
    static constexpr bool k_declares_rest = detail::k_is_detected_exact<const bool, detail::rests_at_zero_op, T>;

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
    static_assert(!detail::k_is_detected<detail::backing_value_op, T>, "catenae: a generator takes no backing");
    static_assert(!k_state || detail::k_is_detected<detail::backing_value_op, T>
                      || (k_has_reset != k_declares_rest && (!k_declares_rest || detail::rests_at_zero_of<T>::value)),
                  "catenae: a generator writes reset(state&) const noexcept, or declares rests_at_zero = "
                  "true: exactly one");
    static_assert(listing::k_list, "catenae: a generator's controls is a control_list of its control ports");
    static_assert(!detail::k_is_detected<detail::key_port_op, T>,
                  "catenae: a generator takes no key: what drives it from a signal is a control");
    static_assert(
        !k_forms || has_controls || !listing::k_list
            || detail::k_is_detected_exact<void, detail::generate_op, T, state, typename output_port::output_view>,
        "catenae: a generator declares void generate(state&, output_view) const noexcept");
    static_assert(!k_forms || !has_controls
                      || detail::generates_with<T, state, typename output_port::output_view, controls>::value,
                  "catenae: a generator with controls declares void generate(state&, output_view, each control's "
                  "input_view) const noexcept");
    static_assert(
        !k_forms || !has_controls
            || detail::k_is_detected_exact<void, detail::generate_held_op, T, state, typename output_port::output_view>,
        "catenae: a generator with controls declares void generate_held(state&, output_view) const noexcept");
    static_assert(
        !k_forms || !has_controls
            || !detail::k_is_detected<detail::generate_of_two_op, T, state, typename output_port::output_view>,
        "catenae: a generator with controls has no generate of two arguments: its held form is "
        "generate_held");
    static_assert(detail::port_units_differ<controls>::value,
                  "catenae: a generator's controls are each of a unit of its own");
    static_assert(std::is_trivially_copyable<T>::value, "catenae: a generator's configuration is trivially copyable");
    static_assert(sizeof(T) <= max_configuration_bytes,
                  "catenae: a generator's configuration is at most 512 bytes; a table is held by view (D54)");

    static constexpr bool rests_at_zero = k_declares_rest; ///< its rest is zero

    /// Whether the generator's author opted it in.
    static constexpr bool opted_in = is_generator<T>::value;
};


CATENAE_END_NAMESPACE

#endif // CATENAE_GENERATOR_TRAITS_H
