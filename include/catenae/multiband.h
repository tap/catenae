/// @file multiband.h
/// @brief `multiband<Crossover, Stages...>`: a crossover, a stage a band and the bands' sum, as one
/// chain, and `multiband_of(crossover, stages...)`, which makes one.
///
/// A multiband is three stages and no class of its own: `multiband<X, A, B, C>` is the type
/// `chain<X, each_band<A, B, C>, band_sum<S, Ch, 3>>`, and so whatever a chain is. Bands that are not
/// to be summed are that chain written without its last stage, `crossover | each_band{a, b, c}`. The
/// crossover's type is the caller's, so which form it is, `redesign::steps` or `redesign::ramps`, is
/// read where it is written.
///
///     auto mb = multiband_of(name<split>(x), name<low>(a), name<mid>(b), name<high>(c));
///     apply_design<split>(mb, wider);              // the crossover's: one hop
///     apply_design<low>(stage<1>(mb), gentler);    // a band's: the chain's hop, then the holder's
///
/// In a longer chain a multiband's three stages flatten into the whole, where `stage<1>` is another
/// stage: the holder is found there by its type, or the multiband is given a name, which keeps it one
/// stage. The bands are aligned by their types; a band whose latency is not exact, a filter among
/// them, is refused there, and `multiband_of<align::by_caller>(...)` makes the same chain over
/// `each_band_by_caller`, its type `multiband_by_caller<...>`.
///
/// What the alias and the maker add to the chain written out is their refusals. A chain's joint
/// compares two counts of channels, so bands of 1, 2 and 3 channels join a stereo crossover of
/// three; here each band is held to the crossover's channels, its format and its layout. The first
/// part is any stage that says it writes bands side by side (`catenae/splits_into_bands.h`). The
/// first refusal that applies is the one message printed.
///
/// | Contract   |                                                                                         |
/// |------------|-----------------------------------------------------------------------------------------|
/// | Ports      | in, the crossover's input; out, the same port, at the bands' ratio                      |
/// | First part | a stage of `splits_into_bands<T>` bands: a `crossover`, one with a name, or an outside one |
/// | Bands      | one stage each, from the lowest up, each of the crossover's channels, format and layout |
/// | Is         | a chain: its calls, state, workspace, latency and tails are the chain's                 |
/// | Formats    | float and double, as `crossover` and `band_sum` have                                    |
/// | Limits     | the input beside it nulls; bands not aligned sum as they arrive; the chain written out  |
/// |            | checks the total of the channels alone                                                  |
///
/// Its requirements, @reqref{CAT-MULTIBAND-001} to @reqref{CAT-MULTIBAND-010}, are in
/// `requirements/multiband.sdoc`, its limits from @reqref{CAT-MULTIBAND-008}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_MULTIBAND_H
#define CATENAE_MULTIBAND_H

#include <tuple>

#include "catenae/band_sum.h"
#include "catenae/crossover.h"
#include "catenae/each_band.h"
#include "catenae/splits_into_bands.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// Whether `T` may be a multiband's first part: a stage that says it writes two bands or more of
    /// its input's channels side by side, whose widths agree with it, and whose bands `band_sum`
    /// takes: interleaved, in its input's format, `float` or `double`. A stage that says nothing has
    /// 0 bands.
    template <typename T>
    constexpr bool is_split() noexcept {
        if constexpr (is_stage<T>::value) {
            using in  = port_facts<typename T::input_port>;
            using out = port_facts<typename T::output_port>;
            return splits_into_bands<T>::value >= 2 && k_audio_channels<typename T::input_port> != 0
                   && k_audio_channels<typename T::output_port>
                          == splits_into_bands<T>::value * k_audio_channels<typename T::input_port>
                   && out::k_arrangement == layout::interleaved
                   && std::is_same<typename in::format, typename out::format>::value
                   && std::is_floating_point<typename out::format>::value;
        }
        else {
            return false;
        }
    }

    /// Whether a band reads and writes what the crossover does: its sample format, and its layout.
    template <typename Crossover, typename Stage>
    constexpr bool is_of_its_format() noexcept {
        using format = typename Crossover::output_port::format;
        using tr     = stage_traits<Stage>;
        return std::is_same<typename port_facts<typename tr::input_port>::format, format>::value
               && std::is_same<typename port_facts<typename tr::output_port>::format, format>::value;
    }

    template <typename Crossover, typename Stage>
    constexpr bool is_of_its_layout() noexcept {
        using tr = stage_traits<Stage>;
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

    template <align Align, typename Crossover, typename... Stages>
    constexpr multiband_refusal refusal_of() noexcept {
        if constexpr (!is_split<Crossover>()) {
            return multiband_refusal::crossover;
        }
        else if constexpr (sizeof...(Stages) != splits_into_bands<Crossover>::value) {
            return multiband_refusal::count;
        }
        else if constexpr (!(is_stage<Stages>::value && ...)) {
            return multiband_refusal::stage;
        }
        else if constexpr ((stage_traits<Stages>::has_key || ...)) {
            return multiband_refusal::key;
        }
        else if constexpr ((stage_traits<Stages>::has_controls || ...)) {
            return multiband_refusal::control;
        }
        else if constexpr (!((k_audio_channels<typename stage_traits<Stages>::input_port>
                              == Crossover::input_port::channels)
                             && ...)) {
            return multiband_refusal::reads;
        }
        else if constexpr (!((k_audio_channels<typename stage_traits<Stages>::output_port>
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
        else if constexpr (!((stage_traits<Stages>::rate_ratio
                              == stage_traits<std::tuple_element_t<0, std::tuple<Stages...>>>::rate_ratio)
                             && ...)) {
            return multiband_refusal::ratio;
        }
        else if constexpr (!(stage_traits<Stages>::is_frame_synchronous && ...)) {
            return multiband_refusal::bursts;
        }
        else if constexpr (Align == align::by_type && !(stage_traits<Stages>::has_exact_latency && ...)) {
            return multiband_refusal::latency;
        }
        else if constexpr (Align == align::by_type
                           && !((reduce(stage_traits<Stages>::exact_latency).down == 1) && ...)) {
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
    template <bool Formed, align Align, typename Crossover, typename... Stages>
    struct multiband_stages {
        using holder_type =
            std::conditional_t<Align == align::by_type, each_band<Stages...>, each_band_by_caller<Stages...>>;
        using sum_type = band_sum<typename Crossover::input_port::format, Crossover::input_port::channels,
                                  splits_into_bands<Crossover>::value>;
        using type     = chain<Crossover, holder_type, sum_type>;

        static constexpr type make(const Crossover& crossover, const Stages&... stages) noexcept {
            return type(crossover, holder_type(stages...), sum_type{});
        }
    };

    template <align Align, typename Crossover, typename... Stages>
    struct multiband_stages<false, Align, Crossover, Stages...> {
        using type = refused_multiband;

        static constexpr type make(const Crossover& crossover, const Stages&... stages) noexcept {
            return type(crossover, stages...);
        }
    };

    template <align Align, typename Crossover, typename... Stages>
    using multiband_stages_for = multiband_stages<refusal_of<Align, Crossover, Stages...>() == multiband_refusal::none,
                                                  Align, Crossover, Stages...>;

    /// The same, and what a multiband refuses.
    template <align Align, typename Crossover, typename... Stages>
    struct multiband_parts : multiband_stages_for<Align, Crossover, Stages...> {
        static constexpr multiband_refusal k_why = refusal_of<Align, Crossover, Stages...>();
        static_assert(k_why != multiband_refusal::crossover,
                      "catenae: a multiband's first part is a crossover, or another stage whose splits_into_bands<> "
                      "says it writes two bands or more of its input's channels side by side, interleaved, in its "
                      "input's format, float or double; a chain that ends in one is "
                      "written `chain | each_band{...} | band_sum<...>{}`");
        static_assert(k_why != multiband_refusal::count,
                      "catenae: a multiband has one stage for each of its crossover's bands");
        static_assert(k_why != multiband_refusal::stage, "catenae: a multiband's bands are stages");
        static_assert(k_why != multiband_refusal::key,
                      "catenae: a multiband carries no key: a stage in a band hears its own band alone");
        static_assert(k_why != multiband_refusal::control,
                      "catenae: a multiband carries no control: a stage in a band moves by its design, between "
                      "calls");
        static_assert(k_why != multiband_refusal::reads,
                      "catenae: a multiband's band reads as many channels as its crossover does");
        static_assert(k_why != multiband_refusal::writes,
                      "catenae: a multiband's band writes as many channels as its crossover reads");
        static_assert(k_why != multiband_refusal::format,
                      "catenae: a multiband's bands read and write its crossover's sample format");
        static_assert(k_why != multiband_refusal::layout,
                      "catenae: a multiband's bands read and write interleaved frames, as its crossover writes");
        static_assert(k_why != multiband_refusal::ratio, "catenae: a multiband's bands run at one ratio");
        static_assert(k_why != multiband_refusal::bursts,
                      "catenae: a multiband's bands are frame-synchronous: wrap a bursting band in steady<>");
        static_assert(k_why != multiband_refusal::latency,
                      "catenae: a multiband aligns bands whose latency is exact; with a band whose latency is not, a "
                      "filter among them, write multiband_of<align::by_caller>(...), of type "
                      "multiband_by_caller<...>, and place a delay where one is wanted");
        static_assert(
            k_why != multiband_refusal::fraction,
            "catenae: a multiband aligns its bands by whole frames; with a band whose exact latency has a "
            "fraction, a FIR of an even count of taps among them, write multiband_of<align::by_caller>(...), of "
            "type multiband_by_caller<...>, and place a delay where one is wanted");
    };

} // namespace detail


/// A multiband: the chain of the crossover, `each_band` of the stages, and `band_sum`.
template <typename Crossover, typename... Stages>
using multiband = typename detail::multiband_parts<align::by_type, Crossover, Stages...>::type;

/// The same with no band held back.
template <typename Crossover, typename... Stages>
using multiband_by_caller = typename detail::multiband_parts<align::by_caller, Crossover, Stages...>::type;


/// A crossover, a stage for each of its bands from the lowest up, and the bands' sum. By type, each
/// band waits for the latest; `multiband_of<align::by_caller>(...)` holds none back.
///
/// Its return type is read without the refusals, which its body makes: a type that asserts would, in a
/// return type, also leave Clang without a function to call, and so with a second message.
template <align Align = align::by_type, typename Crossover, typename... Stages>
constexpr typename detail::multiband_stages_for<Align, Crossover, Stages...>::type
multiband_of(const Crossover& crossover, const Stages&... stages) noexcept {
    return detail::multiband_parts<Align, Crossover, Stages...>::make(crossover, stages...);
}


CATENAE_END_NAMESPACE

#endif // CATENAE_MULTIBAND_H
