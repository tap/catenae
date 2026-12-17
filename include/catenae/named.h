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
/// stage's. It derives from its stage and adds nothing to it.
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
/// | Backing  | its stage's, its entry carrying the name, so a reset names it `backing<Name>(values)`               |
///
/// Its requirements, @reqref{CAT-NAMED-001} to @reqref{CAT-NAMED-004}, are in
/// `requirements/named.sdoc`; what it carries of a backing is @reqref{CAT-CHAIN-031}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_NAMED_H
#define CATENAE_NAMED_H

#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


/// `Stage`, which a chain finds by the type `Name` (`channel_strip.stage<Name>()`).
template <typename Name, typename Stage>
class named : public held_t<Stage> {
    static_assert(is_stage<Stage>::value, "catenae: named<Name, Stage> names a stage");

  public:
    using name_type  = Name;  ///< what a chain finds it by
    using stage_type = Stage; ///< the stage it is

    using Stage::Stage;

    /// The stage's default configuration, where it has one.
    named() = default;

    /// `stage`, named.
    explicit constexpr named(const Stage& stage) noexcept
    : Stage(stage) {}
};


/// A named stage is a stage as its stage is one.
template <typename Name, typename Stage>
struct is_stage<named<Name, Stage>> : is_stage<Stage> {};

/// A named chain is a chain.
template <typename Name, typename Stage>
struct is_chain<named<Name, Stage>> : is_chain<Stage> {};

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
