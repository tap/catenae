/// @file names.h
/// @brief Functions of the outside library's that share a name with functions catenae calls.
//
// Copyright 2026 Timothy Place
//
// A library's names are its own, `packed`, `stage` or `play` among them. An unqualified call in a
// template of catenae's would find these too, by the namespace of a stage, a name, a container or a
// handler of this library's among its arguments, and take one where it is the better match or be
// ambiguous where it is as good. So each is a template that any arguments match and whose return type
// does not compile: a call that so much as finds one, whichever would be chosen, is an error, and the
// build of this project is the test that catenae's calls are qualified (CAT-OUTSIDE-006). Each header
// of this library includes this one, so its chains are formed beside them all. None is defined, and
// none is ever called. A function of catenae's that comes to take a type of a caller's has its name
// added here, and a call written with template arguments of a form the four declarations below do
// not take has a declaration added for it.
//
// One kind of the C ABI's rows is formed by no test of this project: the junction row
// (CATENAE_C_DEFINE_JUNCTION), whose functions take a junction, and this library has none. The
// calls they make are qualified as the other rows' are, and nothing here fails if one of them is not.

#ifndef CATENAE_TESTS_CONSUMER_INCLUDE_OUTSIDE_NAMES_H
#define CATENAE_TESTS_CONSUMER_INCLUDE_OUTSIDE_NAMES_H

#include <type_traits>

#include "outside/namespace.h"

OUTSIDE_BEGIN_NAMESPACE

/// False of every list of types.
template <typename...>
struct never : std::false_type {};


/// The return type of a function no call may find: naming it is the error.
template <typename... Args>
struct found_by_lookup {
    static_assert(never<Args...>::value, "outside: an unqualified call of catenae's found this library's function");
    using type = void;
};


/// A function of this library's named `name`, that a call finds with any arguments, whether it is
/// written with no template argument, with types, with a constant, or with a type and then a
/// constant: the forms catenae's calls have. Only the second has a pack ahead of what is deduced,
/// the types a call writes; a call that writes none is the first's, which asks nothing of how an
/// empty pack is deduced there.
#define OUTSIDE_NEVER_FOUND(name)                                                                                      \
    template <typename First, typename... Rest>                                                                        \
    typename found_by_lookup<First, Rest...>::type name(const First&, const Rest&...) noexcept;                        \
    template <typename... Types, typename First, typename... Rest>                                                     \
    typename found_by_lookup<First, Rest...>::type name(const First&, const Rest&...) noexcept;                        \
    template <auto Constant, typename First, typename... Rest>                                                         \
    typename found_by_lookup<First, Rest...>::type name(const First&, const Rest&...) noexcept;                        \
    template <typename Type, auto Constant, typename First, typename... Rest>                                          \
    typename found_by_lookup<First, Rest...>::type name(const First&, const Rest&...) noexcept;

// What the library's headers call: a chain's parts, a control, a stage made, a holder's reset, a
// played call's pieces, a design read at a frequency.
OUTSIDE_NEVER_FOUND(at_control)
OUTSIDE_NEVER_FOUND(control)
OUTSIDE_NEVER_FOUND(group_delay_at)
OUTSIDE_NEVER_FOUND(handed_on)
OUTSIDE_NEVER_FOUND(in_series)
OUTSIDE_NEVER_FOUND(made)
OUTSIDE_NEVER_FOUND(packed)
OUTSIDE_NEVER_FOUND(play)
OUTSIDE_NEVER_FOUND(play_earliest)
OUTSIDE_NEVER_FOUND(play_piece)
OUTSIDE_NEVER_FOUND(play_scan)
OUTSIDE_NEVER_FOUND(play_take)
OUTSIDE_NEVER_FOUND(response_at)
OUTSIDE_NEVER_FOUND(stage)

// What the test support calls: the harnesses' and the instruments'.
OUTSIDE_NEVER_FOUND(arrival_at)
OUTSIDE_NEVER_FOUND(as_view)
OUTSIDE_NEVER_FOUND(bit_equal)
OUTSIDE_NEVER_FOUND(counts_by)
OUTSIDE_NEVER_FOUND(event_is_exact_at_a_split)
OUTSIDE_NEVER_FOUND(held_after)
OUTSIDE_NEVER_FOUND(law_holds_at)
OUTSIDE_NEVER_FOUND(limited)
OUTSIDE_NEVER_FOUND(limited_of)
OUTSIDE_NEVER_FOUND(observed_group)
OUTSIDE_NEVER_FOUND(observed_quantum)
OUTSIDE_NEVER_FOUND(on_audio_path)
OUTSIDE_NEVER_FOUND(output_of)
OUTSIDE_NEVER_FOUND(output_with_event)
OUTSIDE_NEVER_FOUND(run_in_calls)
OUTSIDE_NEVER_FOUND(same_bits)
OUTSIDE_NEVER_FOUND(signals)
OUTSIDE_NEVER_FOUND(storage_is_ignored)

// What the C ABI's definitions call.
OUTSIDE_NEVER_FOUND(backings_checked)
OUTSIDE_NEVER_FOUND(configuration)
OUTSIDE_NEVER_FOUND(controls_checked)
OUTSIDE_NEVER_FOUND(played_storage)
OUTSIDE_NEVER_FOUND(stamp_and_push)
OUTSIDE_NEVER_FOUND(storage)

#undef OUTSIDE_NEVER_FOUND


OUTSIDE_END_NAMESPACE

#endif // CATENAE_TESTS_CONSUMER_INCLUDE_OUTSIDE_NAMES_H
