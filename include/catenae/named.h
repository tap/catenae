/// @file named.h
/// @brief `named<Name, Stage>`: a stage with a name a chain finds it by, the name a type and the stage unchanged.
///
/// `named<Name, Stage>` is `Stage`, with a name: a chain with two stages of one type reaches each
/// by its name, `channel_strip.stage<Name>()`, where a stage asked for by its type would be ambiguous.
/// `using trim = named<struct trim_name, gain<float, 2>>;` names a gain, and `trim{0.5f, 0}` makes
/// one, by the gain's own constructor; `name<struct pre>(tap{meter})` names a stage already made,
/// its type deduced. The name is any type of the caller's, complete or not, since it is never
/// made. A name is a type, so it is known when the chain's type is formed: there is no name at run
/// time, and none from a string. A named stage is a type of its own, `named<a, gain<float, 2>>` and
/// not `gain<float, 2>`, so a chain finds it by its name or by its whole type, never by its
/// stage's. It derives from its stage and adds no data to it; over a holder with a backing it is
/// reset by its name too.
///
/// | Contract |                                                                                                     |
/// |----------|-----------------------------------------------------------------------------------------------------|
/// | For      | a chain with two stages of one type, or a stage better asked for by its role                        |
/// | Is       | the stage: its ports, numbers, state, workspace, constructors, `design()`, `set_design()` and bits  |
/// | Name     | any type of the caller's, complete or not, never made: `struct trim_name` in the argument is enough |
/// | Reached  | `channel_strip.stage<Name>()` and `stage_state<Name>(state)`, by the whole type, or by position     |
/// | Made     | by the stage's constructors, from a stage (`trim{stage}`), or by `name<Name>(stage)`, deduced       |
/// | Size     | the stage's: the name adds no byte to a configuration, a state or a workspace, and no instruction   |
/// | Controls | its stage's, each entry carrying the name, so a call names a control by `Name`                      |
/// | Backing  | its stage's, or the one a holder it names holds: a reset names it `backing<Name>(values)`           |
///
/// Its requirements, @reqref{CAT-NAMED-001} to @reqref{CAT-NAMED-005}, are in
/// `requirements/named.sdoc`; what it carries of a backing is @reqref{CAT-CHAIN-031}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_NAMED_H
#define CATENAE_NAMED_H

#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// Whether a reset's argument is a backing the caller can write, for the stage `Name`.
    template <typename Name, typename View>
    struct is_view_named : std::false_type {};

    template <typename Name, typename V>
    struct is_view_named<Name, backing_view<Name, V, true, true>> : std::true_type {};

    /// Whether any of a reset's arguments is one. Named, for a template's parameter list: MSVC, as it
    /// compiles C++17 unless told `/permissive-`, reads a fold over `::value` there as a type.
    template <typename Name, typename... Args>
    inline constexpr bool k_names_a_view = (is_view_named<Name, std::decay_t<Args>>::value || ...);

    /// A reset's argument as a holder named `Name` hands it on to what it names, whose backings are
    /// `List`: a view that names the holder becomes one that names the one stage inside with a
    /// backing, by that stage's own type. Any other argument is as it was, and so is a name over
    /// more than one, which the reset has refused (CAT-CHAIN-026).
    template <typename Name, typename List, typename View>
    constexpr decltype(auto) handed_on(const View& view) noexcept {
        if constexpr (is_view_named<Name, View>::value && List::size == 1) {
            using held_stage = typename backing_entry<0, List>::type::stage_type;
            return backing_view<held_stage, typename View::value_type, true>(view.values());
        }
        else {
            return (view);
        }
    }

    /// A holder with a backing inside, named: it publishes that backing under the name too, and its
    /// resets give a view that names it to the stage inside. It adds no data member. Its `reset` is
    /// no overload beside the holder's: an author's own may match a call as well as it, hide it or
    /// be private. Each of its forms hands the call to the holder, which chooses.
    template <typename Name, typename Stage>
    class named_holder : public Stage {
        using held_backings = typename stage_traits<Stage>::backings;

      public:
        /// The holder's, each found by the name too (CAT-NAMED-005).
        using backings = typename backings_under<Name, held_backings>::type;

        using Stage::Stage;

        named_holder() = default;

        explicit constexpr named_holder(const Stage& stage) noexcept
        : Stage(stage) {}

        /// The holder's trusted reset, a view that names it handed on to the stage inside.
        template <typename... Bs>
        void reset_backings(state_of<Stage>& st, const Bs&... bs) const noexcept {
            Stage::reset_backings(st, detail::handed_on<Name, held_backings>(bs)...);
        }

        /// A chain's reset, of a state or of one instance's memory, given a view that names the
        /// holder: its refusals are asked of the backings under the name.
        template <typename Memory, typename... Bs, std::enable_if_t<k_names_a_view<Name, Bs...>, int> = 0>
        decltype(auto) reset(Memory& m, const Bs&... bs) const noexcept {
            if constexpr (accepts_backings<backings, Bs...>()) {
                return static_cast<const Stage&>(*this).reset(m, detail::handed_on<Name, held_backings>(bs)...);
            }
        }

        /// The same of a configuration that is not const, whose author's reset may not be.
        template <typename Memory, typename... Bs, std::enable_if_t<k_names_a_view<Name, Bs...>, int> = 0>
        decltype(auto) reset(Memory& m, const Bs&... bs) noexcept {
            if constexpr (accepts_backings<backings, Bs...>()) {
                return static_cast<Stage&>(*this).reset(m, detail::handed_on<Name, held_backings>(bs)...);
            }
        }

        /// Any other reset the holder has, its arguments forwarded.
        template <typename... As, std::enable_if_t<!k_names_a_view<Name, As...>, int> = 0>
        constexpr auto
        reset(As&&... as) const noexcept -> decltype(std::declval<const Stage&>().reset(std::forward<As>(as)...)) {
            return static_cast<const Stage&>(*this).reset(std::forward<As>(as)...);
        }

        /// The same of a configuration that is not const.
        template <typename... As, std::enable_if_t<!k_names_a_view<Name, As...>, int> = 0>
        constexpr auto reset(As&&... as) noexcept -> decltype(std::declval<Stage&>().reset(std::forward<As>(as)...)) {
            return static_cast<Stage&>(*this).reset(std::forward<As>(as)...);
        }
    };

    /// The class above over a holder whose backings are `List`, and the holder itself where it has
    /// none. The list is an argument and its `size` is not asked through the holder's own name for
    /// it: MSVC holds a list read so to the access an author's private base has.
    template <typename Name, typename Holder, typename List>
    struct named_over {
        using type = named_holder<Name, Holder>;
    };

    template <typename Name, typename Holder>
    struct named_over<Name, Holder, backing_list<>> {
        using type = Holder;
    };

    /// What `named<Name, Stage>` derives from: its stage, or `named_holder` over a stage that
    /// holds one with a backing.
    template <typename Name, typename Stage, bool Holds = k_is_detected<backings_op, Stage>>
    struct named_base {
        using type = held_t<Stage>;
    };

    template <typename Name, typename Stage>
    struct named_base<Name, Stage, true> {
        using held = held_t<Stage>;
        using type = typename named_over<Name, held, typename held::backings>::type;
    };

} // namespace detail


/// `Stage`, which a chain finds by the type `Name` (`channel_strip.stage<Name>()`).
template <typename Name, typename Stage>
class named : public detail::named_base<Name, Stage>::type {
    static_assert(is_stage<Stage>::value, "catenae: named<Name, Stage> names a stage");
    using held_base = typename detail::named_base<Name, Stage>::type;

  public:
    using name_type  = Name;  ///< what a chain finds it by
    using stage_type = Stage; ///< the stage it is

    using held_base::held_base;

    /// The stage's default configuration, where it has one.
    named() = default;

    /// `stage`, named.
    explicit constexpr named(const Stage& stage) noexcept
    : held_base(stage) {}
};


/// A named stage is a stage as its stage is one.
template <typename Name, typename Stage>
struct is_stage<named<Name, Stage>> : is_stage<Stage> {};

/// A named chain is a chain.
template <typename Name, typename Stage>
struct is_chain<named<Name, Stage>> : is_chain<Stage> {};

/// A named stage is exempt from a stage's size where its stage is.
template <typename Name, typename Stage>
struct is_size_exempt<named<Name, Stage>> : is_size_exempt<Stage> {};

/// A named stage holds a view when its stage does.
template <typename Name, typename Stage>
struct holds_view<named<Name, Stage>> : holds_view<Stage> {};


/// `stage`, named `Name`: `name<struct pre>(tap{meter})`.
template <typename Name, typename Stage>
constexpr named<Name, Stage> name(const Stage& stage) noexcept {
    return named<Name, Stage>(stage);
}


CATENAE_END_NAMESPACE

#endif // CATENAE_NAMED_H
