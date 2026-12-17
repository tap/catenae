/// @file views.h
/// @brief How the chain reads and slices a port's views, one form per layout.
//
// Copyright 2026 Timothy Place
//
// An interleaved audio port, a spectrum and a wire port are viewed as one span of values, a
// frame `values_per_frame` of them; a planar audio port as `Ch` spans of one value a frame.
// The chain works on both through these: how many frames a view holds, whether an input is
// whole frames, a slice of frames, and a view of a buffer the workspace owns. A planar
// buffer of `cap` frames holds its channels end to end, channel c from value c x cap. A planar
// port is also viewed over a caller's own containers, `Ch` of them in a `std::array` or a class
// derived from one: what tells such channels, and the views made of them, are here too.

#ifndef CATENAE_DETAIL_VIEWS_H
#define CATENAE_DETAIL_VIEWS_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <utility>

#include "catenae/namespace.h"
#include "catenae/port.h"
#include "catenae/span.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    template <typename Port>
    inline constexpr bool k_is_planar =
        port_facts<Port>::k_kind == signal_kind::audio && port_facts<Port>::k_arrangement == layout::planar;

    /// The `std::array` a caller's channels are, or derive from.
    template <typename X, std::size_t N>
    constexpr std::array<X, N>& channels_of(std::array<X, N>& channels) noexcept {
        return channels;
    }

    /// The same of const channels.
    template <typename X, std::size_t N>
    constexpr const std::array<X, N>& channels_of(const std::array<X, N>& channels) noexcept {
        return channels;
    }

    /// What a caller's channels are: whether `T` is a `std::array` or derives from one, how
    /// many it holds, and one of them as it is reached through a `T` (const where `T` is).
    template <typename T, typename = void>
    struct channel_facts {
        static constexpr bool        k_is_channels = false;
        static constexpr std::size_t k_count       = 0;
        using channel                              = void;
    };

    template <typename T>
    struct channel_facts<T, std::void_t<decltype(detail::channels_of(std::declval<T&>()))>> {
        using array_type = std::remove_reference_t<decltype(detail::channels_of(std::declval<T&>()))>;
        static constexpr bool        k_is_channels = true;
        static constexpr std::size_t k_count       = std::tuple_size<std::remove_const_t<array_type>>::value;
        using channel                              = decltype(std::declval<array_type&>()[0]);
    };

    /// A caller's output channels as an entry reaches them: its own type where the argument
    /// is an lvalue, const where it is a temporary, whose channels are then views.
    template <typename Out>
    using out_channels_t =
        std::conditional_t<std::is_lvalue_reference<Out>::value, std::remove_reference_t<Out>, const Out>;

    /// Whether process over a caller's containers takes these arguments: both ports planar,
    /// both arguments channels, and the entry over spans unable to take them, so that entry
    /// is chosen wherever it was before (CAT-CHAIN-019).
    template <typename InPort, typename OutPort, typename InArg, typename OutArg>
    inline constexpr bool k_takes_channels =
        k_is_planar<InPort> && k_is_planar<OutPort> && channel_facts<std::remove_reference_t<InArg>>::k_is_channels
        && channel_facts<std::remove_reference_t<OutArg>>::k_is_channels
        && !(std::is_convertible<InArg, typename InPort::input_view>::value
             && std::is_convertible<OutArg, typename OutPort::output_view>::value);

    /// The same of a flush, which has an output alone.
    template <typename OutPort, typename OutArg>
    inline constexpr bool k_flushes_into_channels =
        k_is_planar<OutPort> && channel_facts<std::remove_reference_t<OutArg>>::k_is_channels
        && !std::is_convertible<OutArg, typename OutPort::output_view>::value;

    /// Whether `count` bytes from `a` and `bytes` bytes from `b` share none, by address.
    inline bool bytes_apart(const void* a, std::size_t count, const void* b, std::size_t bytes) noexcept {
        const auto x = reinterpret_cast<std::uintptr_t>(a);
        const auto y = reinterpret_cast<std::uintptr_t>(b);
        return count == 0 || bytes == 0 || x + count <= y || y + bytes <= x;
    }

    /// A port viewed as one span of values.
    template <typename Port, bool = k_is_planar<Port>>
    struct views {
        using value_type                         = typename Port::value_type;
        using in_view                            = typename Port::input_view;
        using out_view                           = typename Port::output_view;
        static constexpr std::size_t k_per_frame = Port::values_per_frame;

        static constexpr std::size_t frames(in_view v) noexcept {
            return v.size() / k_per_frame;
        }

        static constexpr std::size_t frames(out_view v) noexcept {
            return v.size() / k_per_frame;
        }

        static constexpr bool whole(in_view v) noexcept {
            return v.size() % k_per_frame == 0;
        }

        static constexpr in_view slice(in_view v, std::size_t from, std::size_t n) noexcept {
            return v.subspan(from * k_per_frame, n * k_per_frame);
        }

        static constexpr out_view slice(out_view v, std::size_t from, std::size_t n) noexcept {
            return v.subspan(from * k_per_frame, n * k_per_frame);
        }

        static constexpr in_view in_of(const value_type* values, std::size_t, std::size_t n) noexcept {
            return in_view(values, n * k_per_frame);
        }

        static constexpr out_view out_of(value_type* values, std::size_t, std::size_t n) noexcept {
            return out_view(values, n * k_per_frame);
        }

        static constexpr in_view as_in(out_view v) noexcept {
            return in_view(v);
        }

        /// Whether an input or an output shares no byte with `bytes` bytes from `values`.
        template <typename View>
        static bool apart(const View& v, const void* values, std::size_t bytes) noexcept {
            return bytes_apart(v.data(), v.size() * sizeof(value_type), values, bytes);
        }
    };

    /// A planar audio port: Ch spans, one per channel, of one value a frame.
    template <typename Port>
    struct views<Port, true> {
        using value_type                         = typename Port::value_type;
        using in_view                            = typename Port::input_view;
        using out_view                           = typename Port::output_view;
        static constexpr std::size_t k_channels  = Port::channels;
        static constexpr std::size_t k_per_frame = Port::values_per_frame;

        static constexpr std::size_t frames(in_view v) noexcept {
            return v[0].size();
        }

        /// The frames every channel of an output has room for.
        static constexpr std::size_t frames(out_view v) noexcept {
            std::size_t least = v[0].size();
            for (const auto& channel : v) {
                least = channel.size() < least ? channel.size() : least;
            }
            return least;
        }

        static constexpr bool whole(in_view v) noexcept {
            for (const auto& channel : v) {
                if (channel.size() != v[0].size()) {
                    return false;
                }
            }
            return true;
        }

        static constexpr in_view slice(in_view v, std::size_t from, std::size_t n) noexcept {
            in_view part{};
            for (std::size_t c = 0; c < k_channels; ++c) {
                part[c] = v[c].subspan(from, n);
            }
            return part;
        }

        static constexpr out_view slice(out_view v, std::size_t from, std::size_t n) noexcept {
            out_view part{};
            for (std::size_t c = 0; c < k_channels; ++c) {
                part[c] = v[c].subspan(from, n);
            }
            return part;
        }

        static constexpr in_view in_of(const value_type* values, std::size_t cap, std::size_t n) noexcept {
            in_view part{};
            for (std::size_t c = 0; c < k_channels; ++c) {
                part[c] = span<const value_type>(values + c * cap, n);
            }
            return part;
        }

        static constexpr out_view out_of(value_type* values, std::size_t cap, std::size_t n) noexcept {
            out_view part{};
            for (std::size_t c = 0; c < k_channels; ++c) {
                part[c] = span<value_type>(values + c * cap, n);
            }
            return part;
        }

        static constexpr in_view as_in(out_view v) noexcept {
            in_view part{};
            for (std::size_t c = 0; c < k_channels; ++c) {
                part[c] = v[c];
            }
            return part;
        }

        /// Whether no channel of an input or an output shares a byte with `bytes` bytes from `values`.
        template <typename View>
        static bool apart(const View& v, const void* values, std::size_t bytes) noexcept {
            for (const auto& channel : v) {
                if (!bytes_apart(channel.data(), channel.size() * sizeof(value_type), values, bytes)) {
                    return false;
                }
            }
            return true;
        }

        /// A caller's channels as the input view: `Channels` is a `std::array` or derives
        /// from one, of the port's count, each a container a span of its values views.
        template <typename Channels>
        static constexpr in_view in_of_channels(const Channels& channels) noexcept {
            static_assert(channel_facts<const Channels>::k_count == k_channels,
                          "catenae: a planar entry takes one container for each of the port's channels");
            static_assert(
                std::is_constructible<span<const value_type>, typename channel_facts<const Channels>::channel>::value,
                "catenae: a planar entry's channels are each a container a span of the port's values views");
            const auto& each = detail::channels_of(channels);
            in_view     part{};
            for (std::size_t c = 0; c < k_channels; ++c) {
                part[c] = span<const value_type>(each[c]);
            }
            return part;
        }

        /// A caller's channels as the output view, by the same rules. Through channels that
        /// are const each is reached const, so each is a view: nothing is written through a
        /// const container.
        template <typename Channels>
        static constexpr out_view out_of_channels(Channels& channels) noexcept {
            static_assert(channel_facts<Channels>::k_count == k_channels,
                          "catenae: a planar entry takes one container for each of the port's channels");
            static_assert(std::is_constructible<span<value_type>, typename channel_facts<Channels>::channel>::value,
                          "catenae: a planar entry's channels are each a container a span of the port's values views");
            auto&    each = detail::channels_of(channels);
            out_view part{};
            for (std::size_t c = 0; c < k_channels; ++c) {
                part[c] = span<value_type>(each[c]);
            }
            return part;
        }
    };

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_DETAIL_VIEWS_H
