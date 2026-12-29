// Copyright 2026 Timothy Place

/// @file multiband.h
/// @brief `multiband<Crossover, Stages...>`: a chain of a crossover, a stage a band and their sum, and
/// `multiband_of(crossover, bands...)`, which makes one.
///
/// Throwaway (docs/sketches/multiband). A multiband is three stages and no class of its own:
///
///     multiband<crossover<float, 2, 3, 4, redesign::steps>, comp_t, comp_t, comp_t>
///         is  chain<crossover<...>, each_band<comp_t, comp_t, comp_t>, band_sum<float, 2, 3>>
///     multiband_of(crossover<float, 2, 3, 4, redesign::steps>{d}, comp, comp, comp)
///         makes one
///
/// The crossover's type is the caller's, so which form it is stands in the code that writes it.
/// Without the sum the caller writes the chain: `crossover | each_band{a, b, c}`. The bands are
/// aligned by their types. A band whose latency is not exact, a filter among them, is refused, and
/// `multiband_of<align::by_caller>(crossover, a, b, c)` is the same chain with `each_band_by_caller`
/// in the middle and no band held back, its type `multiband_by_caller<...>`.
///
/// What this adds to the three written out is its refusals. A chain's joint compares two counts of
/// channels alone, so bands of 1, 2 and 3 channels after a stereo crossover of three join it, and
/// each would hear its neighbour. The first refusal that applies is the only message printed: a
/// multiband that is refused forms no chain.
///
/// A function template and an alias template may not share a name in C++17, and an alias deduces no
/// arguments: hence `multiband_of`. holder/README.md has the other ways and what each costs.

#ifndef SKETCH_MULTIBAND_H
#define SKETCH_MULTIBAND_H

#include "sketch/band_sum.h"
#include "sketch/crossover.h"
#include "sketch/each_band.h"

namespace sketch {


    namespace detail {

        template <typename T>
        using bands_op = decltype(T::bands);

        /// Whether a stage writes `bands` bands of its input's channels side by side, as a crossover and a
        /// filter bank do. `band_sum` and `each_band` count bands too, and do not.
        template <typename T>
        constexpr bool splits_into_bands() noexcept {
            if constexpr (catenae::is_stage<T>::value
                          && catenae::detail::k_is_detected_exact<const std::size_t, bands_op, T>) {
                return k_audio_channels<typename T::input_port> != 0
                       && k_audio_channels<typename T::output_port>
                              == T::bands * k_audio_channels<typename T::input_port>;
            }
            else {
                return false;
            }
        }

        /// Why a multiband is refused, in the order it is asked.
        enum class multiband_refusal : std::uint8_t {
            none,
            crossover,
            count,
            stage,
            key,
            control,
            reads,
            writes,
            latency
        };

        template <catenae::align Align, typename Crossover, typename... Stages>
        constexpr multiband_refusal refusal_of() noexcept {
            if constexpr (!splits_into_bands<Crossover>()) {
                return multiband_refusal::crossover;
            }
            else if constexpr (sizeof...(Stages) != Crossover::bands) {
                return multiband_refusal::count;
            }
            else if constexpr (!(catenae::is_stage<Stages>::value && ...)) {
                return multiband_refusal::stage;
            }
            else if constexpr ((catenae::stage_traits<Stages>::has_key || ...)) {
                return multiband_refusal::key;
            }
            else if constexpr ((catenae::stage_traits<Stages>::has_controls || ...)) {
                return multiband_refusal::control;
            }
            else if constexpr (!((k_audio_channels<typename catenae::stage_traits<Stages>::input_port>
                                  == Crossover::input_port::channels)
                                 && ...)) {
                return multiband_refusal::reads;
            }
            else if constexpr (!((k_audio_channels<typename catenae::stage_traits<Stages>::output_port>
                                  == Crossover::input_port::channels)
                                 && ...)) {
                return multiband_refusal::writes;
            }
            else if constexpr (Align == catenae::align::by_type
                               && !(catenae::stage_traits<Stages>::has_exact_latency && ...)) {
                return multiband_refusal::latency;
            }
            else {
                return multiband_refusal::none;
            }
        }

        /// What stands for a multiband that was refused, so that nothing is said twice.
        struct refused_multiband {
            template <typename... Parts>
            explicit constexpr refused_multiband(const Parts&...) noexcept {}
        };

        /// The three stages of a multiband and their chain, or what stands for them; it says nothing itself.
        template <bool Formed, catenae::align Align, typename Crossover, typename... Stages>
        struct multiband_stages {
            using holder_type = std::conditional_t<Align == catenae::align::by_type, each_band<Stages...>,
                                                   each_band_by_caller<Stages...>>;
            using sum_type =
                band_sum<typename Crossover::input_port::format, Crossover::input_port::channels, Crossover::bands>;
            using type = catenae::chain<Crossover, holder_type, sum_type>;

            static constexpr type make(const Crossover& crossover, const Stages&... stages) noexcept {
                return type(crossover, holder_type(stages...), sum_type{});
            }
        };

        template <catenae::align Align, typename Crossover, typename... Stages>
        struct multiband_stages<false, Align, Crossover, Stages...> {
            using type = refused_multiband;

            static constexpr type make(const Crossover& crossover, const Stages&... stages) noexcept {
                return type(crossover, stages...);
            }
        };

        template <catenae::align Align, typename Crossover, typename... Stages>
        using multiband_stages_for =
            multiband_stages<refusal_of<Align, Crossover, Stages...>() == multiband_refusal::none, Align, Crossover,
                             Stages...>;

        /// The same, and what a multiband refuses.
        template <catenae::align Align, typename Crossover, typename... Stages>
        struct multiband_parts : multiband_stages_for<Align, Crossover, Stages...> {
            static constexpr multiband_refusal why = refusal_of<Align, Crossover, Stages...>();
            static_assert(why != multiband_refusal::crossover,
                          "sketch: a multiband's first part is a crossover, or another stage that writes `bands` bands "
                          "of its input's channels side by side");
            static_assert(why != multiband_refusal::count,
                          "sketch: a multiband has one stage for each of its crossover's bands");
            static_assert(why != multiband_refusal::stage, "sketch: a multiband's bands are stages");
            static_assert(why != multiband_refusal::key,
                          "sketch: a multiband carries no key: a stage in a band hears its own band alone");
            static_assert(why != multiband_refusal::control,
                          "sketch: a multiband carries no control: a stage in a band moves by its design, between "
                          "calls");
            static_assert(why != multiband_refusal::reads,
                          "sketch: a multiband's band reads as many channels as its crossover does");
            static_assert(why != multiband_refusal::writes,
                          "sketch: a multiband's band writes as many channels as its crossover reads");
            static_assert(
                why != multiband_refusal::latency,
                "sketch: a multiband aligns bands whose latency is exact; with a band whose latency is not, a "
                "filter among them, write multiband_of<align::by_caller>(...), of type "
                "multiband_by_caller<...>, and place a delay where one is wanted");
        };

    } // namespace detail


    /// A multiband: the chain of the crossover, `each_band` of the stages, and `band_sum`.
    template <typename Crossover, typename... Stages>
    using multiband = typename detail::multiband_parts<catenae::align::by_type, Crossover, Stages...>::type;


    /// The same with no band held back.
    template <typename Crossover, typename... Stages>
    using multiband_by_caller = typename detail::multiband_parts<catenae::align::by_caller, Crossover, Stages...>::type;


    /// A crossover, a stage for each of its bands from the lowest up, and the bands' sum. By type, each
    /// band waits for the latest; `multiband_of<align::by_caller>(...)` holds none back.
    ///
    /// Its return type is read without the refusals, which its body makes: a type that asserts would, in a
    /// return type, also leave Clang without a function to call, and so with a second message.
    template <catenae::align Align = catenae::align::by_type, typename Crossover, typename... Stages>
    constexpr typename detail::multiband_stages_for<Align, Crossover, Stages...>::type
    multiband_of(const Crossover& crossover, const Stages&... stages) noexcept {
        return detail::multiband_parts<Align, Crossover, Stages...>::make(crossover, stages...);
    }


} // namespace sketch

#endif // SKETCH_MULTIBAND_H
