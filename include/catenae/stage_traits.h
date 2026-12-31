/// @file stage_traits.h
/// @brief What a stage declares, read and checked: `stage_traits<T>` and `is_stage<T>`.
///
/// `stage_traits<T>` reads the members of the stage contract, which its page documents once, and
/// checks each when it is instantiated: a member that is missing or ill-typed fails with one
/// `static_assert` and one fixed message, so a stage's author reads what is wrong and not a cascade
/// of template errors. A stage publishes how its output arrives, and nothing is inferred from a
/// member it leaves out. The traits derive what a stage never declares: `is_frame_synchronous`,
/// which is `input_group == 1`, and `outputs_from_rest(n)`, n L/M for a stage whose input group is
/// 1 and the stage's own for any other. `stage_traits<T>::reset` brings a state to rest in place,
/// zeroed when the stage rests at zero and by its `reset` otherwise, whatever the storage held. A
/// stage opts in by specialising `is_stage<T>`, which a chain asks of each member. A stage's
/// `controls` lists its control ports, or the entries of the stages it holds; a stage with none
/// takes none, the one member whose absence is read, as an empty list. Its `key_port`, a second
/// audio signal it reads and does not output, is folded first into the list the traits publish,
/// so a stage takes at most one key, interleaved and in its own sample type. A stage with a key or
/// controls has a `run` that takes the key's view and then each control's after `out` and a held
/// form, `run_held`, and no `run` of four arguments. A stage whose state views storage its caller
/// supplies, a *backing*, declares `backing_value` and `backing_size()` and rests by a `reset` that
/// takes the backing, and the traits publish its entry, or a holder's members', as `backings`.
///
/// | Contract |                                                                                              |
/// |----------|----------------------------------------------------------------------------------------------|
/// | Members  | the stage contract's table, on its page (`docs/contracts/stage.md`)                          |
/// | Checks   | one `static_assert`, with one fixed message, per missing or ill-typed member                 |
/// | Rest     | `reset(state&)` or `rests_at_zero = true`, exactly one; neither with a backing               |
/// | Plain    | state and workspace: plain aggregates, no constructor, no default member initialiser         |
/// | Size     | a configuration is trivially copyable, and at most 512 bytes unless `is_size_exempt<T>`      |
/// | Derived  | `is_frame_synchronous`, never declared; `outputs_from_rest(n)`, n L/M at an input group of 1 |
/// | Opt-in   | `is_stage<T>`, specialised by the stage's author; the traits do not require it               |
/// | Controls | `controls`, a `control_list`; `run` with each view after `out`, `run_held`, no `run` of four |
/// | Key      | `key_port`, a `port<S, K>` of the input's storage, interleaved; first in the published list  |
/// | Backing  | `backing_value`, `backing_size()`, `reset(state&, span<backing_value>) const noexcept`       |
///
/// The stage contract's requirements, from @reqref{CAT-STAGE-001}, are in `requirements/stage.sdoc`;
/// what a stage with a key or controls declares is @reqref{CAT-STAGE-020}, and one with a backing
/// @reqref{CAT-STAGE-025}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_STAGE_TRAITS_H
#define CATENAE_STAGE_TRAITS_H

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>
#include <utility>

#include "catenae/detail/detector.h"
#include "catenae/fwd.h"
#include "catenae/namespace.h"
#include "catenae/narrow.h"
#include "catenae/port.h"
#include "catenae/ratio.h"
#include "catenae/span.h"

CATENAE_BEGIN_NAMESPACE


/// Whether a type is a stage that may join a chain; its author specialises it.
template <typename T>
struct is_stage : std::false_type {};

/// A const stage is the stage it is, so a trait reads a `constexpr` chain through `decltype`.
template <typename T>
struct is_stage<const T> : is_stage<T> {};

/// Whether a type is a chain: its arrival numbers are composed from its stages', and it alone may
/// declare `is_frame_synchronous`.
template <typename T>
struct is_chain : std::false_type {};

/// A const chain is a chain.
template <typename T>
struct is_chain<const T> : is_chain<T> {};

/// Whether the limit of 512 bytes on a configuration is on the stages a type holds, each of them, and
/// not on the type: a chain's is. The author of anything else that holds stages specialises it, as
/// true where it holds several and as that stage's where it holds one. It is the author's promise,
/// which nothing checks, that the type reads `stage_traits` of each stage it holds, where each is held
/// to the limit, and keeps no table of its own beside them.
template <typename T>
struct is_size_exempt : is_chain<T> {};

/// A const type is exempt where its type is.
template <typename T>
struct is_size_exempt<const T> : is_size_exempt<T> {};


namespace detail {

    /// A stage as another holds it: its own type. The traits read the const type that `decltype`
    /// gives a constant, but nothing holds one (CAT-CHAIN-017).
    template <typename T>
    struct held {
        static_assert(!std::is_const<T>::value && !std::is_volatile<T>::value,
                      "catenae: a stage that another holds is named by its own type, not the const type decltype "
                      "gives a constant: let the constructor deduce it, or write std::remove_const_t");
        using type = T;
    };

} // namespace detail


/// A stage as another holds it: `T` itself, and a refusal where `T` is the const type `decltype`
/// gives a constant. What holds a stage declares its member as `held_t<T>`.
template <typename T>
using held_t = typename detail::held<T>::type;


/// The controls a stage takes. A stage that runs declares its control ports, in the order its
/// `run` takes them after `out`; a holder publishes its members' entries, each a `control_at`.
template <typename... Entries>
struct control_list {
    static constexpr std::size_t size = sizeof...(Entries); ///< how many
};


/// An entry of a list: `Stage`'s control of `Port`'s unit, `Stage` the stage that runs, or the
/// `named` stage it is.
template <typename Stage, typename Port>
struct control_at {
    using stage_type = Stage; ///< the stage it drives
    using port_type  = Port;  ///< its port: its unit and its format
};


/// The backings a stage takes: its own, one entry, or a holder's members', each a `backing_at`.
template <typename... Entries>
struct backing_list {
    static constexpr std::size_t size = sizeof...(Entries); ///< how many
};


/// An entry of a list: `Stage`'s backing of `Value`s, `Stage` the stage that declares it, or the
/// `named` stage it is. An entry inside a holder with a name derives from this.
template <typename Stage, typename Value>
struct backing_at {
    using stage_type = Stage; ///< the stage it backs
    using value_type = Value; ///< one of its values
};


namespace detail {

    template <typename T>
    using backing_value_op = typename T::backing_value;
    template <typename T>
    using backings_op = typename T::backings;
    template <typename T>
    using backing_size_op = decltype(std::declval<const T&>().backing_size());
    template <typename T, typename S, typename V>
    using backed_reset_op =
        std::enable_if_t<noexcept(std::declval<const T&>().reset(std::declval<S&>(), std::declval<span<V>>())),
                         decltype(std::declval<const T&>().reset(std::declval<S&>(), std::declval<span<V>>()))>;

    /// The list a stage publishes: its own backing's entry, a holder's members', or none.
    template <typename T, bool Own = k_is_detected<backing_value_op, T>, bool Holds = k_is_detected<backings_op, T>>
    struct backings_of {
        using type = backing_list<>;
    };

    template <typename T>
    struct backings_of<T, true, false> {
        using type = backing_list<backing_at<T, typename T::backing_value>>;
    };

    template <typename T, bool Own>
    struct backings_of<T, Own, true> {
        using type = typename T::backings;
    };

    /// An entry inside a holder with a name: the entry it was, found by that name too.
    template <typename Name, typename Entry>
    struct backing_under : Entry {};

    /// The list of a holder with a name: each entry of the holder's under it.
    template <typename Name, typename List>
    struct backings_under;

    template <typename Name, typename... Es>
    struct backings_under<Name, backing_list<Es...>> {
        using type = backing_list<backing_under<Name, Es>...>;
    };

    template <typename... Lists>
    struct concat_backings {
        using type = backing_list<>;
    };

    template <typename... Es>
    struct concat_backings<backing_list<Es...>> {
        using type = backing_list<Es...>;
    };

    template <typename... As, typename... Bs, typename... Rest>
    struct concat_backings<backing_list<As...>, backing_list<Bs...>, Rest...>
    : concat_backings<backing_list<As..., Bs...>, Rest...> {};

} // namespace detail


namespace detail {

    template <typename T>
    using controls_op = typename T::controls;

    template <typename T>
    struct is_control_port : std::false_type {};

    template <typename F, typename Unit>
    struct is_control_port<control_port<F, Unit>> : std::true_type {};

    template <typename T>
    struct is_control_at : std::false_type {};

    template <typename Stage, typename Port>
    struct is_control_at<control_at<Stage, Port>> : std::bool_constant<is_control_port<Port>::value> {};

    /// A member's key, which a holder publishes as it publishes a member's control.
    template <typename Stage, typename Port>
    struct is_control_at<control_at<Stage, keyed<Port>>> : std::true_type {};

    /// What a stage's `controls` is: a list of its ports (a stage that runs), of entries (a
    /// holder), or neither; and the list of entries `stage_traits` publishes for it.
    template <typename T, typename Declared>
    struct published {
        static constexpr bool k_list    = false;
        static constexpr bool k_holder  = false;
        static constexpr bool k_running = false;
        using type                      = control_list<>;
    };

    template <typename T>
    struct published<T, control_list<>> {
        static constexpr bool k_list    = true;
        static constexpr bool k_holder  = false;
        static constexpr bool k_running = false;
        using type                      = control_list<>;
    };

    template <typename T, typename E, typename... Es>
    struct published<T, control_list<E, Es...>> {
        static constexpr bool k_running = is_control_port<E>::value && (is_control_port<Es>::value && ...);
        static constexpr bool k_holder  = is_control_at<E>::value && (is_control_at<Es>::value && ...);
        static constexpr bool k_list    = k_running || k_holder;
        using type = std::conditional_t<k_running, control_list<control_at<T, E>, control_at<T, Es>...>,
                                        std::conditional_t<k_holder, control_list<E, Es...>, control_list<>>>;
    };

    /// A run that takes the controls after `out`.
    template <typename T, typename S, typename W, typename I, typename O, typename... C>
    using run_with_op = std::enable_if_t<
        noexcept(std::declval<const T&>().run(std::declval<S&>(), std::declval<W&>(), std::declval<I>(),
                                              std::declval<O>(), std::declval<C>()...)),
        decltype(std::declval<const T&>().run(std::declval<S&>(), std::declval<W&>(), std::declval<I>(),
                                              std::declval<O>(), std::declval<C>()...))>;

    /// The held form.
    template <typename T, typename S, typename W, typename I, typename O>
    using run_held_op =
        std::enable_if_t<noexcept(std::declval<const T&>().run_held(std::declval<S&>(), std::declval<W&>(),
                                                                    std::declval<I>(), std::declval<O>())),
                         decltype(std::declval<const T&>().run_held(std::declval<S&>(), std::declval<W&>(),
                                                                    std::declval<I>(), std::declval<O>()))>;

    /// Any run of four arguments, noexcept or not: what a stage with controls has none of.
    template <typename T, typename S, typename W, typename I, typename O>
    using run_of_four_op = decltype(std::declval<const T&>().run(std::declval<S&>(), std::declval<W&>(),
                                                                 std::declval<I>(), std::declval<O>()));

    /// Whether a stage's run takes its list's controls, each as its port's view.
    template <typename T, typename S, typename W, typename I, typename O, typename List>
    struct runs_with : std::false_type {};

    template <typename T, typename S, typename W, typename I, typename O, typename... St, typename... P>
    struct runs_with<T, S, W, I, O, control_list<control_at<St, P>...>>
    : std::bool_constant<k_is_detected_exact<std::size_t, run_with_op, T, S, W, I, O, typename P::input_view...>> {};

    /// Whether no two of a list's entries are of one unit.
    template <typename List>
    struct units_differ : std::true_type {};

    template <typename S0, typename P0, typename... St, typename... P>
    struct units_differ<control_list<control_at<S0, P0>, control_at<St, P>...>>
    : std::bool_constant<(!std::is_same<typename P0::unit_type, typename P::unit_type>::value && ...)
                         && units_differ<control_list<control_at<St, P>...>>::value> {};

    template <typename T>
    using key_port_op = typename T::key_port;

    /// What a stage's `key_port` is: a `port<S, K>`, and interleaved.
    template <typename P>
    struct key_port_facts {
        static constexpr bool k_audio       = false;
        static constexpr bool k_interleaved = false;
        using value_type                    = void;
    };

    template <typename S, std::size_t Ch, layout L>
    struct key_port_facts<port<S, Ch, L>> {
        static constexpr bool k_audio       = true;
        static constexpr bool k_interleaved = L == layout::interleaved;
        using value_type                    = storage_t<S>;
    };

    /// What a key is compared with: the storage of a stage's input's samples, a spectrum's parts.
    template <typename P>
    struct sample_storage {
        using type = typename P::value_type;
    };

    template <typename S, std::size_t Ch, std::size_t Bins>
    struct sample_storage<spectrum<S, Ch, Bins>> {
        using type = storage_t<S>;
    };

    /// A stage's list with its key first, where it declares one that is a key.
    template <typename T, typename Key, typename List, bool Keyed>
    struct with_key {
        using type = List;
    };

    template <typename T, typename Key, typename... Es>
    struct with_key<T, Key, control_list<Es...>, true> {
        using type = control_list<control_at<T, keyed<Key>>, Es...>;
    };

    /// How many of a list's entries are keys.
    template <typename List>
    struct keys_in : std::integral_constant<std::size_t, 0> {};

    template <typename... St, typename... P>
    struct keys_in<control_list<control_at<St, P>...>>
    : std::integral_constant<std::size_t, (std::size_t{0} + ...
                                           + (std::is_same<typename P::unit_type, key_kind>::value ? 1u : 0u))> {};

} // namespace detail


/// The workspace of a stage that needs none.
struct no_workspace {};


/// A stage's latency in output frames: its nominal value and the deviation from it. A nominal value
/// that is a filter's group delay at one frequency is below 0 where that is, as a boosting bell's is at DC.
struct stage_latency {
    float nominal;   ///< the stored nominal latency, finite, of either sign
    float deviation; ///< how far the delay departs from it; 0 when exact
};


/// The largest configuration of a single stage, in bytes; a larger table is held by view. What holds
/// stages, where `is_size_exempt<T>` is true, may be larger.
inline constexpr std::size_t max_configuration_bytes = 512;


namespace detail {

    template <typename T>
    using input_port_op = typename T::input_port;
    template <typename T>
    using output_port_op = typename T::output_port;
    template <typename T>
    using state_op = typename T::state;
    template <typename T>
    using workspace_op = typename T::workspace;
    template <typename T>
    using rate_ratio_op = decltype(T::rate_ratio);
    template <typename T>
    using input_group_op = decltype(T::input_group);
    template <typename T>
    using max_shortfall_op = decltype(T::max_shortfall);
    template <typename T>
    using max_lead_op = decltype(T::max_lead);
    template <typename T>
    using output_quantum_op = decltype(T::output_quantum);
    template <typename T>
    using is_in_place_op = decltype(T::is_in_place);
    template <typename T>
    using is_frame_synchronous_op = decltype(T::is_frame_synchronous);
    template <typename T>
    using has_exact_latency_op = decltype(T::has_exact_latency);
    template <typename T>
    using exact_latency_op = decltype(T::exact_latency);
    template <typename T>
    using rests_at_zero_op = decltype(T::rests_at_zero);
    template <typename T, typename S>
    using reset_op = std::enable_if_t<noexcept(std::declval<const T&>().reset(std::declval<S&>())),
                                      decltype(std::declval<const T&>().reset(std::declval<S&>()))>;
    template <typename T, typename S, typename W, typename I, typename O>
    using run_op = std::enable_if_t<noexcept(std::declval<const T&>().run(std::declval<S&>(), std::declval<W&>(),
                                                                          std::declval<I>(), std::declval<O>())),
                                    decltype(std::declval<const T&>().run(std::declval<S&>(), std::declval<W&>(),
                                                                          std::declval<I>(), std::declval<O>()))>;
    template <typename T, typename S>
    using outputs_for_op = decltype(std::declval<const T&>().outputs_for(std::declval<const S&>(), std::size_t{}));
    template <typename T, typename S>
    using frames_needed_op = decltype(std::declval<const T&>().frames_needed(std::declval<const S&>(), std::size_t{}));
    template <typename T>
    using max_outputs_for_op = decltype(std::integral_constant<std::size_t, T::max_outputs_for(std::size_t{1})>{});
    template <typename T>
    using outputs_from_rest_op = decltype(std::integral_constant<std::size_t, T::outputs_from_rest(std::size_t{1})>{});
    template <typename T>
    using latency_op = decltype(std::declval<const T&>().latency());
    template <typename T>
    using tail_frames_op = decltype(std::declval<const T&>().tail_frames());
    template <typename T>
    using practical_tail_frames_op = decltype(std::declval<const T&>().practical_tail_frames());
    template <typename T>
    using flush_residue_op = decltype(std::declval<const T&>().flush_residue());

    /// Whether a type is a plain aggregate: what a state and a workspace are.
    template <typename T>
    inline constexpr bool k_is_plain_storage =
        std::is_trivially_copyable<T>::value && std::is_standard_layout<T>::value
        && std::is_trivially_default_constructible<T>::value && std::is_aggregate<T>::value;

    template <typename T, bool = k_is_detected_exact<const std::size_t, input_group_op, T>>
    struct input_group_of : std::integral_constant<std::size_t, 1> {};

    template <typename T>
    struct input_group_of<T, true> : std::integral_constant<std::size_t, T::input_group> {};

    template <typename T, bool = k_is_detected_exact<const std::size_t, output_quantum_op, T>>
    struct output_quantum_of : std::integral_constant<std::size_t, 1> {};

    template <typename T>
    struct output_quantum_of<T, true> : std::integral_constant<std::size_t, T::output_quantum> {};

    template <typename T, bool = k_is_detected_exact<const bool, is_in_place_op, T>>
    struct is_in_place_of : std::false_type {};

    template <typename T>
    struct is_in_place_of<T, true> : std::bool_constant<T::is_in_place> {};

    template <typename T, bool = k_is_detected_exact<const bool, has_exact_latency_op, T>>
    struct has_exact_latency_of : std::false_type {};

    template <typename T>
    struct has_exact_latency_of<T, true> : std::bool_constant<T::has_exact_latency> {};

    template <typename T, bool = k_is_detected_exact<const bool, rests_at_zero_op, T>>
    struct rests_at_zero_of : std::false_type {};

    template <typename T>
    struct rests_at_zero_of<T, true> : std::bool_constant<T::rests_at_zero> {};

    /// Each ratio member's value, or a stand-in where it is absent or ill-typed.
    template <typename T>
    constexpr ratio rate_ratio_of() noexcept {
        if constexpr (k_is_detected_exact<const ratio, rate_ratio_op, T>) {
            return T::rate_ratio;
        }
        else {
            return ratio{1, 1};
        }
    }

    template <typename T>
    constexpr ratio max_shortfall_of() noexcept {
        if constexpr (k_is_detected_exact<const ratio, max_shortfall_op, T>) {
            return T::max_shortfall;
        }
        else {
            return ratio{0, 1};
        }
    }

    template <typename T>
    constexpr ratio max_lead_of() noexcept {
        if constexpr (k_is_detected_exact<const ratio, max_lead_op, T>) {
            return T::max_lead;
        }
        else {
            return ratio{0, 1};
        }
    }

    template <typename T>
    constexpr ratio exact_latency_of() noexcept {
        if constexpr (k_is_detected_exact<const ratio, exact_latency_op, T>) {
            return T::exact_latency;
        }
        else {
            return ratio{0, 1};
        }
    }

    /// Whether max_outputs_for(n) is n, over the sizes a buffer is likely to be.
    template <typename T>
    constexpr bool max_outputs_is_identity() noexcept {
        if constexpr (k_is_detected<max_outputs_for_op, T>) {
            constexpr std::size_t sizes[] = {0, 1, 2, 3, 5, 7, 16, 64, 100, 128, 480, 512, 1000, 4096};
            for (const std::size_t n : sizes) {
                if (T::max_outputs_for(n) != n) {
                    return false;
                }
            }
            return true;
        }
        else {
            return false;
        }
    }

} // namespace detail


/// A stage's contract, read through its members and checked when instantiated.
template <typename T>
struct stage_traits {
    using input_port  = detail::detected_t<detail::input_port_op, T>;  ///< the port it reads
    using output_port = detail::detected_t<detail::output_port_op, T>; ///< the port it writes
    using state       = detail::detected_t<detail::state_op, T>;       ///< what an instance remembers
    using workspace   = detail::detected_t<detail::workspace_op, T>;   ///< what a call needs

  private:
    using declared_controls = typename detail::detector<control_list<>, void, detail::controls_op, T>::type;
    using publishing        = detail::published<T, declared_controls>;
    using declared_key      = detail::detected_t<detail::key_port_op, T>;
    using key_facts         = detail::key_port_facts<declared_key>;
    static constexpr bool k_declares_key = detail::k_is_detected<detail::key_port_op, T>;
    static constexpr bool k_folds_key =
        k_declares_key && !publishing::k_holder && key_facts::k_audio && key_facts::k_interleaved;

  public:
    /// The entries the stage takes after `out`, each `control_at<Stage, Port>`: for a stage that
    /// runs, its key first, `keyed<key_port>`, then its own control ports, the stage itself in
    /// each; for a holder, its members' entries. A stage with neither a `key_port` nor a
    /// `controls` member takes none, the two members whose absence says something.
    using controls = typename detail::with_key<T, declared_key, typename publishing::type, k_folds_key>::type;

    /// Whether it takes a key: its own, or a member's that it carries.
    static constexpr bool has_key = detail::keys_in<controls>::value != 0;

    /// Whether it takes a control besides a key.
    static constexpr bool has_controls = controls::size != detail::keys_in<controls>::value;

    /// Whether its list is its members' entries, which a holder publishes, and not its own ports.
    static constexpr bool publishes_members = publishing::k_holder;

  private:
    static constexpr bool k_entries  = controls::size != 0;                     // a key or a control
    static constexpr bool k_runs_own = publishing::k_running || k_declares_key; // its own, not a member's
    static constexpr bool k_ports    = is_port<input_port>::value && is_port<output_port>::value;
    static constexpr bool k_storage =
        detail::k_is_detected<detail::state_op, T> && detail::k_is_detected<detail::workspace_op, T>;
    // Both ways to rest are looked for, so that exactly one is declared (DEV-014).
    static constexpr bool k_has_reset     = detail::k_is_detected_exact<void, detail::reset_op, T, state>;
    static constexpr bool k_declares_rest = detail::k_is_detected_exact<const bool, detail::rests_at_zero_op, T>;
    // A backing of its own: the stage declares backing_value and is not a holder.
    static constexpr bool k_own_backing =
        detail::k_is_detected<detail::backing_value_op, T> && !detail::k_is_detected<detail::backings_op, T>;

  public:
    /// The backings it takes: its own, or its members' where it holds stages.
    using backings = typename detail::backings_of<T>::type;

    /// Whether it takes a backing, its own or a member's: its reset then takes each.
    static constexpr bool has_backing = backings::size != 0;

    /// Whether the backing it takes is its own.
    static constexpr bool owns_backing = k_own_backing;

    static_assert(std::is_class<T>::value, "catenae: a stage is a class: its configuration");
    static_assert(detail::k_is_detected<detail::input_port_op, T>,
                  "catenae: a stage declares input_port, the port type it reads");
    static_assert(detail::k_is_detected<detail::output_port_op, T>,
                  "catenae: a stage declares output_port, the port type it writes");
    static_assert(!detail::k_is_detected<detail::input_port_op, T> || is_port<input_port>::value,
                  "catenae: a stage's input_port is a port type: port, spectrum or wire_port");
    static_assert(!detail::k_is_detected<detail::output_port_op, T> || is_port<output_port>::value,
                  "catenae: a stage's output_port is a port type: port, spectrum or wire_port");
    static_assert(detail::k_is_detected_exact<const ratio, detail::rate_ratio_op, T>,
                  "catenae: a stage declares static constexpr ratio rate_ratio, its L/M");
    static_assert(!detail::k_is_detected_exact<const ratio, detail::rate_ratio_op, T>
                      || (is_reduced(detail::rate_ratio_of<T>()) && detail::rate_ratio_of<T>().up != 0),
                  "catenae: a stage's rate_ratio is a reduced ratio{up, down}, neither of them 0");
    static_assert(detail::k_is_detected<detail::state_op, T>,
                  "catenae: a stage declares state, the plain aggregate one instance remembers");
    static_assert(!detail::k_is_detected<detail::state_op, T> || detail::k_is_plain_storage<state>,
                  "catenae: a stage's state is a plain aggregate: trivially copyable, standard-layout, "
                  "with no constructor and no default member initialisers");
    static_assert(detail::k_is_detected<detail::workspace_op, T>,
                  "catenae: a stage declares workspace, what a call needs (no_workspace when it needs none)");
    static_assert(!detail::k_is_detected<detail::workspace_op, T> || detail::k_is_plain_storage<workspace>,
                  "catenae: a stage's workspace is a plain aggregate: trivially copyable, standard-layout, "
                  "with no constructor and no default member initialisers");
    static_assert(!detail::k_is_detected<detail::state_op, T> || k_own_backing
                      || (k_has_reset != k_declares_rest && (!k_declares_rest || detail::rests_at_zero_of<T>::value)),
                  "catenae: a stage writes reset(state&) const noexcept, or declares rests_at_zero = true: "
                  "exactly one");
    static_assert(!detail::k_is_detected<detail::state_op, T> || !k_own_backing || (!k_has_reset && !k_declares_rest),
                  "catenae: a stage with a backing has neither reset(state&) nor rests_at_zero: its reset takes "
                  "the backing");
    static_assert(
        !detail::k_is_detected<detail::state_op, T> || !k_own_backing
            || detail::k_is_detected_exact<void, detail::backed_reset_op, T, state,
                                           typename detail::detector<int, void, detail::backing_value_op, T>::type>,
        "catenae: a stage with a backing declares void reset(state&, span<backing_value>) const noexcept");
    static_assert(!k_own_backing || detail::k_is_detected_exact<std::size_t, detail::backing_size_op, T>,
                  "catenae: a stage with a backing declares std::size_t backing_size() const noexcept, the values "
                  "one state needs");
    static_assert(detail::k_is_detected_exact<const std::size_t, detail::input_group_op, T>,
                  "catenae: a stage declares static constexpr std::size_t input_group");
    static_assert(detail::input_group_of<T>::value >= 1, "catenae: a stage's input_group is at least 1");
    static_assert(detail::k_is_detected_exact<const ratio, detail::max_shortfall_op, T>,
                  "catenae: a stage declares static constexpr ratio max_shortfall");
    static_assert(detail::k_is_detected_exact<const ratio, detail::max_lead_op, T>,
                  "catenae: a stage declares static constexpr ratio max_lead");
    static_assert(detail::k_is_detected_exact<const std::size_t, detail::output_quantum_op, T>,
                  "catenae: a stage declares static constexpr std::size_t output_quantum");
    static_assert(detail::output_quantum_of<T>::value >= 1, "catenae: a stage's output_quantum is at least 1");
    // A chain carries its own, derived from its composed input_group by the library and
    // never written by hand; every other stage leaves it to the traits.
    static_assert(!detail::k_is_detected<detail::is_frame_synchronous_op, T> || is_chain<T>::value,
                  "catenae: a stage never declares is_frame_synchronous: stage_traits derives it (D35)");
    static_assert(detail::k_is_detected_exact<const bool, detail::is_in_place_op, T>,
                  "catenae: a stage declares static constexpr bool is_in_place");
    static_assert(!detail::is_in_place_of<T>::value
                      || (std::is_same<input_port, output_port>::value && detail::input_group_of<T>::value == 1
                          && detail::max_outputs_is_identity<T>()),
                  "catenae: a stage is in place only with one port type, input_group 1 and max_outputs_for(n) == n");
    static_assert(detail::k_is_detected_exact<const bool, detail::has_exact_latency_op, T>,
                  "catenae: a stage declares static constexpr bool has_exact_latency");
    static_assert(!detail::has_exact_latency_of<T>::value
                      || detail::k_is_detected_exact<const ratio, detail::exact_latency_op, T>,
                  "catenae: a stage with has_exact_latency declares static constexpr ratio exact_latency");
    static_assert(publishing::k_list,
                  "catenae: a stage's controls is a control_list: of its control ports, or of control_at entries "
                  "where it holds stages");
    static_assert(!k_declares_key || !publishing::k_holder,
                  "catenae: a stage that holds stages publishes their keys and declares no key_port");
    static_assert(!k_declares_key || key_facts::k_audio,
                  "catenae: a stage's key_port is a port<S, K>: audio it reads and does not output");
    static_assert(!k_declares_key || !key_facts::k_audio || key_facts::k_interleaved,
                  "catenae: a key is interleaved, port<S, K>; a planar key is refused");
    static_assert(
        !k_declares_key || !key_facts::k_audio || !is_port<input_port>::value
            || std::is_same<typename key_facts::value_type, typename detail::sample_storage<input_port>::type>::value,
        "catenae: a key is in its stage's own sample type: convert it in the chain that makes it");
    static_assert(
        !(k_ports && k_storage) || k_entries || k_declares_key || !publishing::k_list
            || detail::k_is_detected_exact<std::size_t, detail::run_op, T, state, workspace,
                                           typename input_port::input_view, typename output_port::output_view>,
        "catenae: a stage declares std::size_t run(state&, workspace&, input_view, output_view) "
        "const noexcept");
    static_assert(!(k_ports && k_storage) || !k_entries
                      || detail::runs_with<T, state, workspace, typename input_port::input_view,
                                           typename output_port::output_view, controls>::value,
                  "catenae: a stage with a key or controls declares std::size_t run(state&, workspace&, input_view, "
                  "output_view, its key's input_view, then each control's) const noexcept");
    static_assert(
        !(k_ports && k_storage) || !k_entries
            || detail::k_is_detected_exact<std::size_t, detail::run_held_op, T, state, workspace,
                                           typename input_port::input_view, typename output_port::output_view>,
        "catenae: a stage with a key or controls declares std::size_t run_held(state&, workspace&, input_view, "
        "output_view) const noexcept");
    static_assert(!(k_ports && k_storage) || !k_entries
                      || !detail::k_is_detected<detail::run_of_four_op, T, state, workspace,
                                                typename input_port::input_view, typename output_port::output_view>,
                  "catenae: a stage with a key or controls has no run of four arguments: its held form is run_held");
    static_assert(!k_runs_own || detail::input_group_of<T>::value == 1,
                  "catenae: a stage that takes a key or a control is frame-synchronous, input_group 1");
    static_assert(!publishing::k_running || detail::units_differ<controls>::value,
                  "catenae: a stage's controls are each of a unit of its own");
    static_assert(!k_storage || detail::k_is_detected_exact<std::size_t, detail::outputs_for_op, T, state>,
                  "catenae: a stage declares std::size_t outputs_for(const state&, std::size_t)");
    static_assert(!k_storage || detail::k_is_detected_exact<std::size_t, detail::frames_needed_op, T, state>,
                  "catenae: a stage declares std::size_t frames_needed(const state&, std::size_t)");
    static_assert(detail::k_is_detected<detail::max_outputs_for_op, T>,
                  "catenae: a stage declares static constexpr std::size_t max_outputs_for(std::size_t)");
    static_assert(detail::input_group_of<T>::value == 1 || detail::k_is_detected<detail::outputs_from_rest_op, T>,
                  "catenae: a stage whose input_group is above 1 declares static constexpr std::size_t "
                  "outputs_from_rest(std::size_t)");
    static_assert(detail::k_is_detected_exact<stage_latency, detail::latency_op, T>,
                  "catenae: a stage declares stage_latency latency() const");
    static_assert(detail::k_is_detected_exact<std::size_t, detail::tail_frames_op, T>,
                  "catenae: a stage declares std::size_t tail_frames() const");
    static_assert(detail::k_is_detected_exact<std::size_t, detail::practical_tail_frames_op, T>,
                  "catenae: a stage declares std::size_t practical_tail_frames() const");
    static_assert(detail::k_is_detected_exact<float, detail::flush_residue_op, T>,
                  "catenae: a stage declares float flush_residue() const");
    static_assert(std::is_trivially_copyable<T>::value, "catenae: a stage's configuration is trivially copyable (D54)");
    static_assert(is_size_exempt<T>::value || sizeof(T) <= max_configuration_bytes,
                  "catenae: a stage's configuration is at most 512 bytes; a larger table is held by view (D54)");

    static constexpr ratio       rate_ratio        = detail::rate_ratio_of<T>();             ///< L/M, reduced
    static constexpr std::size_t input_group       = detail::input_group_of<T>::value;       ///< as declared
    static constexpr ratio       max_shortfall     = detail::max_shortfall_of<T>();          ///< as declared
    static constexpr ratio       max_lead          = detail::max_lead_of<T>();               ///< as declared
    static constexpr std::size_t output_quantum    = detail::output_quantum_of<T>::value;    ///< as declared
    static constexpr bool        is_in_place       = detail::is_in_place_of<T>::value;       ///< may run in place
    static constexpr bool        has_exact_latency = detail::has_exact_latency_of<T>::value; ///< as declared
    static constexpr ratio       exact_latency     = detail::exact_latency_of<T>();          ///< when exact
    static constexpr bool        rests_at_zero     = k_declares_rest;                        ///< its rest is zero

    /// Derived, never declared: every call of n frames writes exactly n L/M.
    static constexpr bool is_frame_synchronous = input_group == 1;

    /// Whether the stage's author opted it in; a format its battery does not pin is not.
    static constexpr bool opted_in = is_stage<T>::value;

    /// The frames the first n input frames write from rest, exactly: the stage's own when
    /// it declares one (it must when its input_group is above 1, where `max_shortfall` and
    /// `max_lead` only bound the count), n L/M otherwise.
    static constexpr std::size_t outputs_from_rest(std::size_t n) noexcept {
        if constexpr (detail::k_is_detected<detail::outputs_from_rest_op, T>) {
            return T::outputs_from_rest(n);
        }
        else {
            return narrow<std::size_t>(std::uint64_t{n} * rate_ratio.up / rate_ratio.down);
        }
    }

    /// Brings a state to rest in place: the stage's reset, or zero when it rests at zero.
    static void reset(const T& configuration, state& st) noexcept {
        static_assert(!has_backing, "catenae: a stage with a backing is reset with it: its chain's "
                                    "reset(state&, backing<Stage>(values)...)");
        if constexpr (k_declares_rest) {
            static_cast<void>(configuration);
            std::memset(&st, 0, sizeof(state)); // the memset behind rests_at_zero (DEV-006)
        }
        else if constexpr (!has_backing) {
            configuration.reset(st);
        }
    }
};


/// A const stage's contract is the stage's: `stage_traits<decltype(channel_strip)>` for a `constexpr`
/// chain `channel_strip`, with no `std::remove_cv_t` (CAT-CHAIN-017).
template <typename T>
struct stage_traits<const T> : stage_traits<T> {};


CATENAE_END_NAMESPACE

#endif // CATENAE_STAGE_TRAITS_H
