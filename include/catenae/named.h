/// @file named.h
/// @brief `named<Name, Stage>`: a stage with a name a chain finds it by, the name a type and the
/// stage unchanged.
///
/// | Contract  |                                                                                |
/// |-----------|--------------------------------------------------------------------------------|
/// | For       | a chain with two stages of one type, or a stage better asked for by its role:  |
/// |           | `using trim = named<struct trim_name, gain<float, 2>>;` then `trim{0.5f, 0}`   |
/// | Is        | the stage: its ports, its numbers, its state and workspace, its constructors,  |
/// |           | `design()` and `set_design()`, and the bits it writes                          |
/// | Name      | any type of the caller's, complete or not; it is never made, so `struct trim_name` |
/// |           | written in the template argument is enough                                     |
/// | Reached   | `strip.stage<Name>()` and `stage_state<Name>(state)`, or by the whole type,    |
/// |           | `strip.stage<trim>()`, or by position as before                                |
/// | Made      | by the stage's own constructors, from a stage (`trim{stage}`), or by           |
/// |           | `name<Name>(stage)`, which deduces the stage's type: `name<struct pre>(tap{meter})` |
/// | Size      | the stage's: the name adds no byte to a configuration, a state or a workspace, |
/// |           | and no instruction to a call                                                   |
/// | Limits    | a name is a type, so it is known when the chain's type is formed: there is no  |
/// |           | name at run time, and none from a string. A named stage is a type of its own:  |
/// |           | `named<a, gain<float, 2>>` is not `gain<float, 2>`, and joins a chain as either |
/// | Rationale | D13, D54, CAT-CHAIN-016; the maintainer's choice, 2026-12-03                   |
///
/// @req{CAT-NAMED-001} `named<Name, Stage>` meets the stage contract as `Stage` does: `Stage`'s
/// ports, numbers, state and workspace, its size and its bits; it is trivially copyable, and
/// `is_chain` and `holds_view` say of it what they say of `Stage`.
/// @req{CAT-NAMED-002} `stage<Name>()` and `stage_state<Name>(state)` reach the one stage of a
/// chain named `Name` and its part of a state, the ones its position reaches, so two stages of
/// one type are each reached by a name; a name two stages share does not compile.
/// @req{CAT-NAMED-003} `name<Name>(stage)` is `named<Name, Stage>` made from `stage`, its type
/// deduced; `named<Name, T>` of a `T` that is not a stage does not compile.
// Copyright 2026 Timothy Place and the catenae contributors
#ifndef CATENAE_NAMED_H
#define CATENAE_NAMED_H

#include <type_traits>

#include "catenae/chain.h"
#include "catenae/namespace.h"
#include "catenae/stage_traits.h"
#include "catenae/table_view.h"

CATENAE_BEGIN_NAMESPACE

/// @brief `Stage`, which a chain finds by the type `Name` (`strip.stage<Name>()`).
template <typename Name, typename Stage>
class named : public detail::held_t<Stage> {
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

/// @brief `stage`, named `Name`: `name<struct pre>(tap{meter})`.
template <typename Name, typename Stage>
constexpr named<Name, Stage> name(const Stage& stage) noexcept {
    return named<Name, Stage>(stage);
}

CATENAE_END_NAMESPACE

#endif // CATENAE_NAMED_H
