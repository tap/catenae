/// @file analyzer_traits.h
/// @brief What an analyzer declares, read and checked: `analyzer_traits<T>` and `is_analyzer<T>`.
///
/// An analyzer reads a signal and writes nothing: a meter, a pitch tracker. `tap<Ch, Analyzer>` is
/// the stage that holds one and passes its input through, and its results are read on the chain's
/// thread and leave it through a mailbox. `analyzer_traits<T>` reads the members of the analyzer
/// contract, which its page documents once, and checks each when it is instantiated, with one
/// `static_assert` for each that is missing or ill-typed. One that declares an output port, a
/// backing, a control or a key fails too, since a tap would leave it unused, and so does a hop of 0
/// frames. The names a stage declares those by, `backing_value`, `backings`, `controls` and
/// `key_port`, are reserved in an analyzer: a public type of one of them is refused whatever it is.
/// An analyzer opts in by specialising `is_analyzer<T>`.
///
/// | Contract |                                                                                         |
/// |----------|-----------------------------------------------------------------------------------------|
/// | Members  | the analyzer contract's table, on its page (`docs/contracts/analyzer.md`)               |
/// | Reads    | an input port, and writes nothing; `tap<Ch, Analyzer>` puts one in a chain              |
/// | Takes    | no backing, no control and no key: a type that declares one does not compile            |
/// | Results  | one every `hop_frames`, at least 1, over the last `window_frames`; a count that wraps   |
/// | Rest     | as a stage's: `reset(state&) const noexcept` or `rests_at_zero = true`, exactly one     |
///
/// Its requirements, @reqref{CAT-ANALYZER-001} to @reqref{CAT-ANALYZER-007}, are in
/// `requirements/analyzer.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_ANALYZER_TRAITS_H
#define CATENAE_ANALYZER_TRAITS_H

#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <utility>

#include "catenae/detail/detector.h"
#include "catenae/namespace.h"
#include "catenae/port.h"
#include "catenae/stage_traits.h"

CATENAE_BEGIN_NAMESPACE


/// Whether a type is an analyzer; its author specialises it.
template <typename T>
struct is_analyzer : std::false_type {};


namespace detail {

    /// The type a count of frames is declared with, named by its value too, so that a member that is
    /// not a constant (one its constructor sets, one defined out of line) is not detected.
    template <std::size_t Frames, typename Declared>
    struct declared_frames {
        using type = Declared;
    };

    template <typename T>
    using hop_frames_op = typename declared_frames<T::hop_frames, decltype(T::hop_frames)>::type;
    template <typename T>
    using window_frames_op = typename declared_frames<T::window_frames, decltype(T::window_frames)>::type;
    template <typename T>
    using result_type_op = typename T::result_type;
    template <typename T, typename S, typename I>
    using analyze_op =
        std::enable_if_t<noexcept(std::declval<const T&>().analyze(std::declval<S&>(), std::declval<I>())),
                         decltype(std::declval<const T&>().analyze(std::declval<S&>(), std::declval<I>()))>;
    template <typename T, typename S>
    using result_op = std::decay_t<decltype(std::declval<const T&>().result(std::declval<const S&>()))>;
    template <typename T, typename S>
    using results_ready_op = decltype(std::declval<const T&>().results_ready(std::declval<const S&>()));

    /// Whether an analyzer's hop is 0 frames: false where the member is absent, ill-typed or no
    /// constant, which has a message of its own.
    template <typename T, bool = k_is_detected_exact<const std::size_t, hop_frames_op, T>>
    struct hop_is_zero : std::false_type {};

    template <typename T>
    struct hop_is_zero<T, true> : std::bool_constant<T::hop_frames == 0> {};

} // namespace detail


/// An analyzer's contract, read through its members and checked when instantiated.
template <typename T>
struct analyzer_traits {
    using input_port  = detail::detected_t<detail::input_port_op, T>;  ///< what it reads
    using state       = detail::detected_t<detail::state_op, T>;       ///< what one instance remembers
    using result_type = detail::detected_t<detail::result_type_op, T>; ///< what a result is

  private:
    static constexpr bool k_state = detail::k_is_detected<detail::state_op, T>;
    // Both ways to rest are looked for, so that exactly one is declared (DEV-014).
    static constexpr bool k_has_reset     = detail::k_is_detected_exact<void, detail::reset_op, T, state>;
    static constexpr bool k_declares_rest = detail::k_is_detected_exact<const bool, detail::rests_at_zero_op, T>;
    // What a stage may take and an analyzer may not: a public type of the name, an empty list among
    // them. A private one is not seen.
    static constexpr bool k_declares_backing =
        detail::k_is_detected<detail::backing_value_op, T> || detail::k_is_detected<detail::backings_op, T>;
    static constexpr bool k_declares_controls = detail::k_is_detected<detail::controls_op, T>;
    static constexpr bool k_declares_key      = detail::k_is_detected<detail::key_port_op, T>;

  public:
    static_assert(std::is_class<T>::value, "catenae: an analyzer is a class: its configuration");
    static_assert(detail::k_is_detected<detail::input_port_op, T> && is_port<input_port>::value,
                  "catenae: an analyzer declares input_port, the port type it reads");
    static_assert(!detail::k_is_detected<detail::output_port_op, T>,
                  "catenae: an analyzer has no output port: tap<Ch, Analyzer> passes the audio through");
    static_assert(detail::k_is_detected_exact<const std::size_t, detail::hop_frames_op, T>,
                  "catenae: an analyzer declares static constexpr std::size_t hop_frames");
    static_assert(!detail::hop_is_zero<T>::value,
                  "catenae: an analyzer's hop_frames is at least 1: a result completes every hop_frames");
    static_assert(detail::k_is_detected_exact<const std::size_t, detail::window_frames_op, T>,
                  "catenae: an analyzer declares static constexpr std::size_t window_frames");
    static_assert(k_state, "catenae: an analyzer declares state, the plain aggregate one instance remembers");
    static_assert(!k_state || detail::k_is_plain_storage<state>,
                  "catenae: an analyzer's state is a plain aggregate: trivially copyable, standard-layout, "
                  "with no constructor and no default member initialisers");
    static_assert(!k_declares_backing, "catenae: an analyzer takes no backing: what it remembers is in its state");
    static_assert(!k_declares_controls,
                  "catenae: an analyzer takes no control: its parameters are its design's, set between calls");
    static_assert(!k_declares_key, "catenae: an analyzer takes no key: it reads its input port alone");
    static_assert(!k_state || k_declares_backing
                      || (k_has_reset != k_declares_rest && (!k_declares_rest || detail::rests_at_zero_of<T>::value)),
                  "catenae: an analyzer writes reset(state&) const noexcept, or declares rests_at_zero = true: "
                  "exactly one");
    static_assert(
        !(k_state && is_port<input_port>::value) || k_declares_controls || k_declares_key
            || detail::k_is_detected_exact<void, detail::analyze_op, T, state, typename input_port::input_view>,
        "catenae: an analyzer declares void analyze(state&, input_view) const noexcept");
    static_assert(detail::k_is_detected<detail::result_type_op, T>, "catenae: an analyzer declares result_type");
    static_assert(!k_state || detail::k_is_detected_exact<result_type, detail::result_op, T, state>,
                  "catenae: an analyzer declares result(const state&) const, returning its result_type");
    static_assert(!k_state || detail::k_is_detected_exact<std::uint32_t, detail::results_ready_op, T, state>,
                  "catenae: an analyzer declares std::uint32_t results_ready(const state&) const, a count that wraps");
    static_assert(std::is_trivially_copyable<T>::value, "catenae: an analyzer's configuration is trivially copyable");

    static constexpr bool rests_at_zero = k_declares_rest; ///< its rest is zero

    /// Whether the analyzer's author opted it in.
    static constexpr bool opted_in = is_analyzer<T>::value;
};


CATENAE_END_NAMESPACE

#endif // CATENAE_ANALYZER_TRAITS_H
