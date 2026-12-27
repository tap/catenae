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
/// The first part is a stage that says it splits its input into bands (splits_into_bands.h): the
/// crossover, a filter bank or either with a name. A chain that ends in one is not, and is written
/// `chain | each_band{a, b, c} | band_sum<...>{}`.
///
/// What this adds to the three written out is its refusals, `each_band<>`'s among them in this one's
/// words. A chain's joint compares two counts of channels alone, so bands of 1, 2 and 3 channels
/// after a stereo crossover of three join it, and each would hear its neighbour. The first refusal
/// that applies is the only message printed: a multiband that is refused forms no chain.
///
/// A band is reached in two hops, the chain's to the holder and the holder's to the band. In a
/// multiband alone the holder is `stage<1>()`. A multiband flattens into a chain around it, so there
/// it is found by its type, or a multiband given a name is one stage of that chain and is reached by
/// it: `apply_design<low>(stage<1>(stage<voice>(chain)), design)`.
///
/// A function template and an alias template may not share a name in C++17, and an alias deduces no
/// arguments: hence `multiband_of`. holder/README.md has the other ways and what each costs.

#ifndef SKETCH_MULTIBAND_H
#define SKETCH_MULTIBAND_H

#include "sketch/band_sum.h"
#include "sketch/crossover.h"
#include "sketch/each_band.h"
#include "sketch/splits_into_bands.h"

namespace sketch {


    namespace detail {

        /// Whether `T` may be a multiband's first part: a stage that says it writes bands of its input's
        /// channels side by side, and whose widths agree with it. A stage that says nothing has 0 bands,
        /// and no stage's output has 0 channels.
        template <typename T>
        constexpr bool is_split() noexcept {
            if constexpr (catenae::is_stage<T>::value) {
                return k_audio_channels<typename T::input_port> != 0
                       && k_audio_channels<typename T::output_port>
                              == splits_into_bands<T>::value * k_audio_channels<typename T::input_port>;
            }
            else {
                return false;
            }
        }

        /// Whether a band reads and writes what the crossover does: its sample format, and its layout.
        template <typename Crossover, typename Stage>
        constexpr bool is_of_its_format() noexcept {
            using format = typename Crossover::output_port::format;
            using tr     = catenae::stage_traits<Stage>;
            return std::is_same<typename catenae::detail::port_facts<typename tr::input_port>::format, format>::value
                   && std::is_same<typename catenae::detail::port_facts<typename tr::output_port>::format,
                                   format>::value;
        }

        template <typename Crossover, typename Stage>
        constexpr bool is_of_its_layout() noexcept {
            using tr = catenae::stage_traits<Stage>;
            return k_alike<typename tr::input_port, typename Crossover::output_port>
                   && k_alike<typename tr::output_port, typename Crossover::output_port>;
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
            format,
            layout,
            ratio,
            bursts,
            latency,
            fraction
        };

        template <catenae::align Align, typename Crossover, typename... Stages>
        constexpr multiband_refusal refusal_of() noexcept {
            if constexpr (!is_split<Crossover>()) {
                return multiband_refusal::crossover;
            }
            else if constexpr (sizeof...(Stages) != splits_into_bands<Crossover>::value) {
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
            else if constexpr (!(is_of_its_format<Crossover, Stages>() && ...)) {
                return multiband_refusal::format;
            }
            else if constexpr (!(is_of_its_layout<Crossover, Stages>() && ...)) {
                return multiband_refusal::layout;
            }
            else if constexpr (!((catenae::stage_traits<Stages>::rate_ratio
                                  == catenae::stage_traits<std::tuple_element_t<0, std::tuple<Stages...>>>::rate_ratio)
                                 && ...)) {
                return multiband_refusal::ratio;
            }
            else if constexpr (!(catenae::stage_traits<Stages>::is_frame_synchronous && ...)) {
                return multiband_refusal::bursts;
            }
            else if constexpr (Align == catenae::align::by_type
                               && !(catenae::stage_traits<Stages>::has_exact_latency && ...)) {
                return multiband_refusal::latency;
            }
            else if constexpr (Align == catenae::align::by_type
                               && !((catenae::reduce(catenae::stage_traits<Stages>::exact_latency).down == 1) && ...)) {
                return multiband_refusal::fraction;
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
            using sum_type    = band_sum<typename Crossover::input_port::format, Crossover::input_port::channels,
                                         splits_into_bands<Crossover>::value>;
            using type        = catenae::chain<Crossover, holder_type, sum_type>;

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
                          "sketch: a multiband's first part is a crossover, or another stage whose splits_into_bands<> "
                          "says it writes bands of its input's channels side by side; a chain that ends in one is "
                          "written `chain | each_band{...} | band_sum<...>{}`");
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
            static_assert(why != multiband_refusal::format,
                          "sketch: a multiband's bands read and write its crossover's sample format");
            static_assert(why != multiband_refusal::layout,
                          "sketch: a multiband's bands read and write interleaved frames, as its crossover writes");
            static_assert(why != multiband_refusal::ratio, "sketch: a multiband's bands run at one ratio");
            static_assert(why != multiband_refusal::bursts,
                          "sketch: a multiband's bands are frame-synchronous: wrap a bursting band in steady<>");
            static_assert(
                why != multiband_refusal::latency,
                "sketch: a multiband aligns bands whose latency is exact; with a band whose latency is not, a "
                "filter among them, write multiband_of<align::by_caller>(...), of type "
                "multiband_by_caller<...>, and place a delay where one is wanted");
            static_assert(
                why != multiband_refusal::fraction,
                "sketch: a multiband aligns its bands by whole frames; with a band whose exact latency has a "
                "fraction, a FIR of an even count of taps among them, write multiband_of<align::by_caller>(...), of "
                "type multiband_by_caller<...>, and place a delay where one is wanted");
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
