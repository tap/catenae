/// @file port.h
/// @brief Ports: the types a stage reads and writes, and the joint that proves two meet.
///
/// A stage declares what it reads and what it writes as port types, and two stages join when
/// one's output port is the next one's input port. A port has a signal kind, each its own
/// template: time-domain audio, `port<S, Ch, L>`, interleaved (the native layout) or planar as
/// `Ch` spans; frames of transform coefficients, `spectrum<S, Ch, Bins>`, the channels end to
/// end; wire bytes, `wire_port<Format, Ch>`, which only `unpack` reads and only `pack` writes, at
/// a chain's edges; and a control, `control_port<Format, Unit>`, one value a frame in a unit of
/// `catenae/unit.h`, its format `float`, `double` or the unit's own. The sample format and the
/// channel count are compile-time numbers in every kind. A `joint<Index, Out, In>` stands between
/// each two stages of a chain: forming it proves the two ports are one type, or fails with a fixed
/// message for the way they differ, so a chain whose ports do not meet does not compile. Two
/// joints are not of one type: a plain port of one interleaved channel feeds a control port of
/// its format, and a control port feeds such a plain port.
///
/// | Contract |                                                                                          |
/// |----------|------------------------------------------------------------------------------------------|
/// | Audio    | `port<S, Ch>` interleaved, `port<S, Ch, layout::planar>` as `Ch` spans                   |
/// | Spectrum | `spectrum<S, Ch, Bins>`: `Ch * Bins` values of `complex<storage>`, channels end to end   |
/// | Wire     | `wire_port<Format, Ch>`: bytes; the formats are in namespace `wire` (`catenae/wire.h`)   |
/// | Control  | `control_port<Format, Unit>`: one channel; `control_port_for<S, Unit>` from a stage's S  |
/// | Key      | `keyed<port<S, K>>`: a stage's `key_port` as an entry of its list, K values a frame      |
/// | Views    | `input_view`, `output_view`: what a stage's `run` takes for the port                     |
/// | Joint    | one type; or a plain mono port and a control of its format, either way round             |
/// | Refused  | `joint<Index, Out, In>`: one fixed message per way two ports can differ                  |
///
/// Its requirements, @reqref{CAT-PORT-001} to @reqref{CAT-PORT-004}, are in
/// `requirements/port.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_PORT_H
#define CATENAE_PORT_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "catenae/fwd.h"
#include "catenae/namespace.h"
#include "catenae/sample_format.h"
#include "catenae/span.h"
#include "catenae/unit.h"

CATENAE_BEGIN_NAMESPACE


/// What a port carries: each kind is its own template.
enum class signal_kind : std::uint8_t {
    audio,    ///< time-domain samples
    spectrum, ///< frames of transform coefficients
    wire,     ///< packed bytes, only at a chain's edges
    control,  ///< one value a frame in a stated unit
};


/// Time-domain audio in sample format `S`, `Ch` channels, interleaved or planar.
template <typename S, std::size_t Ch, layout L>
struct port {
    static_assert(is_sample_format<S>::value,
                  "catenae: a port carries a sample format: float, double or a fixed<> tag, never a raw integer");
    static_assert(Ch >= 1, "catenae: a port has at least one channel");
    using format                                  = S;                  ///< the sample format
    using value_type                              = storage_t<S>;       ///< what the port's spans hold
    static constexpr signal_kind kind             = signal_kind::audio; ///< what it carries
    static constexpr std::size_t channels         = Ch;                 ///< channels, a compile-time constant
    static constexpr layout      arrangement      = L;                  ///< interleaved or planar
    static constexpr std::size_t values_per_frame = Ch;                 ///< values in one frame

    /// What a stage reads: one span, or Ch spans when planar.
    using input_view =
        std::conditional_t<L == layout::interleaved, span<const value_type>, std::array<span<const value_type>, Ch>>;

    /// What a stage writes.
    using output_view =
        std::conditional_t<L == layout::interleaved, span<value_type>, std::array<span<value_type>, Ch>>;
};


/// Frames of `Bins` transform coefficients per channel, channels end to end.
template <typename S, std::size_t Ch, std::size_t Bins>
struct spectrum {
    static_assert(is_sample_format<S>::value, "catenae: a spectrum carries a sample format");
    static_assert(Ch >= 1 && Bins >= 1, "catenae: a spectrum has at least one channel and one bin");
    using format                                  = S;                      ///< the sample format of each part
    using value_type                              = complex<storage_t<S>>;  ///< one coefficient
    static constexpr signal_kind kind             = signal_kind::spectrum;  ///< what it carries
    static constexpr std::size_t channels         = Ch;                     ///< channels
    static constexpr std::size_t bins             = Bins;                   ///< coefficients per channel
    static constexpr std::size_t values_per_frame = Ch * Bins;              ///< values in one frame
    using input_view                              = span<const value_type>; ///< what a stage reads
    using output_view                             = span<value_type>;       ///< what a stage writes
};


/// The wire formats (catenae/wire.h): what unpack reads and pack writes.
namespace wire {}


/// Packed bytes in a wire format: the outer port of `unpack` and `pack` only.
template <typename Format, std::size_t Ch>
struct wire_port {
    static_assert(Ch >= 1, "catenae: a wire port has at least one channel");
    using format                                  = Format;                   ///< the wire format
    using value_type                              = std::byte;                ///< what the port's spans hold
    static constexpr signal_kind kind             = signal_kind::wire;        ///< what it carries
    static constexpr std::size_t channels         = Ch;                       ///< channels
    static constexpr std::size_t bytes_per_sample = Format::bytes_per_sample; ///< bytes a sample
    static constexpr std::size_t values_per_frame = Ch * bytes_per_sample;    ///< bytes a frame
    using input_view                              = span<const std::byte>;    ///< what unpack reads
    using output_view                             = span<std::byte>;          ///< what pack writes
};


/// A control: one channel, one value a frame, in `Unit` (`catenae/unit.h`). Its format is
/// `float`, `double` or the unit's own fixed-point format, and no other.
template <typename Format, typename Unit>
struct control_port {
    static_assert(is_unit<Unit>::value,
                  "catenae: a control's unit is one of unit::frequency, unit::octaves, unit::level, unit::phase "
                  "and unit::frames");
    static_assert(std::is_same<Format, float>::value || std::is_same<Format, double>::value
                      || std::is_same<Format, typename detail::unit_format<Unit>::type>::value,
                  "catenae: a control port carries float, double or its unit's own fixed-point format");
    using format                                  = Format;                 ///< the sample format
    using value_type                              = storage_t<Format>;      ///< what the port's spans hold
    using unit_type                               = Unit;                   ///< what its numbers mean
    static constexpr signal_kind kind             = signal_kind::control;   ///< what it carries
    static constexpr std::size_t channels         = 1;                      ///< one, always
    static constexpr std::size_t values_per_frame = 1;                      ///< one value a frame
    using input_view                              = span<const value_type>; ///< what a stage reads
    using output_view                             = span<value_type>;       ///< what a stage writes
};


/// The control port of `Unit` for a stage of sample type `S`: `S` in `float` and `double`,
/// the unit's own fixed-point format otherwise.
template <typename S, typename Unit>
using control_port_for = control_port<control_format_t<S, Unit>, Unit>;

/// What a key is found by among a list's entries: no unit, a tag never made, only named.
struct key_kind;


/// A stage's key as an entry of its list, `control_at<Stage, keyed<Port>>`: `Port`, the
/// `port<S, K>` a stage declares as its `key_port`, is audio it reads beside its input and does
/// not output, K values a frame, interleaved.
template <typename Port>
struct keyed {
    using key_port                                = Port;                      ///< the stage's key_port
    using format                                  = typename Port::format;     ///< its sample format
    using value_type                              = typename Port::value_type; ///< what its spans hold
    using unit_type                               = key_kind;                  ///< no unit: audio
    static constexpr signal_kind kind             = signal_kind::audio;        ///< what it carries
    static constexpr std::size_t channels         = Port::channels;            ///< its own count
    static constexpr std::size_t values_per_frame = Port::channels;            ///< one a channel
    using input_view                              = span<const value_type>;    ///< what a stage reads
};


/// Whether a type is a port.
template <typename T>
struct is_port : std::false_type {};

template <typename S, std::size_t Ch, layout L>
struct is_port<port<S, Ch, L>> : std::true_type {};

template <typename S, std::size_t Ch, std::size_t Bins>
struct is_port<spectrum<S, Ch, Bins>> : std::true_type {};

template <typename F, std::size_t Ch>
struct is_port<wire_port<F, Ch>> : std::true_type {};

template <typename F, typename Unit>
struct is_port<control_port<F, Unit>> : std::true_type {};


namespace detail {

    /// What a joint compares, safe for any type (a non-port compares as a non-port).
    template <typename T, bool = is_port<T>::value>
    struct port_facts {
        static constexpr bool        k_is_port     = false;
        static constexpr signal_kind k_kind        = signal_kind::audio;
        static constexpr std::size_t k_channels    = 0;
        static constexpr layout      k_arrangement = layout::interleaved;
        static constexpr std::size_t k_bins        = 0;
        using format                               = void;
    };

    template <typename S, std::size_t Ch, layout L>
    struct port_facts<port<S, Ch, L>, true> {
        static constexpr bool        k_is_port     = true;
        static constexpr signal_kind k_kind        = signal_kind::audio;
        static constexpr std::size_t k_channels    = Ch;
        static constexpr layout      k_arrangement = L;
        static constexpr std::size_t k_bins        = 0;
        using format                               = S;
    };

    template <typename S, std::size_t Ch, std::size_t Bins>
    struct port_facts<spectrum<S, Ch, Bins>, true> {
        static constexpr bool        k_is_port     = true;
        static constexpr signal_kind k_kind        = signal_kind::spectrum;
        static constexpr std::size_t k_channels    = Ch;
        static constexpr layout      k_arrangement = layout::interleaved;
        static constexpr std::size_t k_bins        = Bins;
        using format                               = S;
    };

    template <typename F, std::size_t Ch>
    struct port_facts<wire_port<F, Ch>, true> {
        static constexpr bool        k_is_port     = true;
        static constexpr signal_kind k_kind        = signal_kind::wire;
        static constexpr std::size_t k_channels    = Ch;
        static constexpr layout      k_arrangement = layout::interleaved;
        static constexpr std::size_t k_bins        = 0;
        using format                               = F;
    };

    template <typename F, typename Unit>
    struct port_facts<control_port<F, Unit>, true> {
        static constexpr bool        k_is_port     = true;
        static constexpr signal_kind k_kind        = signal_kind::control;
        static constexpr std::size_t k_channels    = 1;
        static constexpr layout      k_arrangement = layout::interleaved;
        static constexpr std::size_t k_bins        = 0;
        using format                               = F;
    };

    /// Whether a port is a plain one of one interleaved channel: what joins a control.
    template <typename P>
    inline constexpr bool k_is_plain_mono =
        port_facts<P>::k_kind == signal_kind::audio && port_facts<P>::k_channels == 1
        && port_facts<P>::k_arrangement == layout::interleaved;

    /// Whether two ports form one of the joints a control makes that are not one type: a plain
    /// mono port into a control of its format, or a control into such a plain port.
    template <typename Out, typename In>
    inline constexpr bool k_is_control_joint =
        std::is_same<typename port_facts<Out>::format, typename port_facts<In>::format>::value
        && ((k_is_plain_mono<Out> && port_facts<In>::k_kind == signal_kind::control)
            || (port_facts<Out>::k_kind == signal_kind::control && k_is_plain_mono<In>));

} // namespace detail


/// The joint between stage `Index`'s output port and the next stage's input port. Forming
/// it proves the two are one type, or one of a control's two joints that are not, or fails
/// with the message for the way they differ.
template <std::size_t Index, typename Out, typename In>
struct joint {
    using out = detail::port_facts<Out>; ///< what the output port is
    using in  = detail::port_facts<In>;  ///< what the input port is
    static_assert(out::k_is_port && in::k_is_port, "catenae: a joint joins two ports");

    /// One of a control's joints that are not one type (CAT-PORT-004).
    static constexpr bool control_joint = detail::k_is_control_joint<Out, In>;
    static_assert(!(out::k_kind == signal_kind::control || in::k_kind == signal_kind::control)
                      || std::is_same<Out, In>::value || control_joint,
                  "catenae: a control joins its own unit, or a plain port of one channel in its format");
    static_assert(!(out::k_kind == signal_kind::spectrum && in::k_kind == signal_kind::audio),
                  "catenae: a spectrum cannot feed a time-domain port");
    static_assert(!(out::k_kind == signal_kind::audio && in::k_kind == signal_kind::spectrum),
                  "catenae: a time-domain port cannot feed a spectrum");
    static_assert(out::k_kind != signal_kind::wire && in::k_kind != signal_kind::wire,
                  "catenae: a wire port joins nothing inside a chain: only unpack reads one and pack writes one");

    /// The kinds agree, and neither is a control, whose joints are the assertion's above.
    static constexpr bool same_kind = out::k_kind == in::k_kind && out::k_kind != signal_kind::control;
    static_assert(!same_kind || std::is_same<typename out::format, typename in::format>::value,
                  "catenae: one stage's output and the next stage's input carry different sample formats");
    static_assert(!same_kind || out::k_channels == in::k_channels,
                  "catenae: one stage's output and the next stage's input have different channel counts");
    static_assert(
        !same_kind || out::k_arrangement == in::k_arrangement,
        "catenae: one stage's output and the next stage's input have different layouts (interleaved, planar)");
    static_assert(!same_kind || out::k_bins == in::k_bins,
                  "catenae: one stage's output and the next stage's input have different numbers of bins");
    static_assert(std::is_same<Out, In>::value || control_joint || out::k_kind == signal_kind::control
                      || in::k_kind == signal_kind::control,
                  "catenae: one stage's output port is not the next stage's input port");
    static constexpr std::size_t index = Index; ///< the stage whose output it is
    static constexpr bool        value = true;  ///< formed: the ports meet
};


CATENAE_END_NAMESPACE

#endif // CATENAE_PORT_H
