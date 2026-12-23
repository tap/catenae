// Copyright 2026 Timothy Place
#ifndef GRIN_SCHEMA_H
#define GRIN_SCHEMA_H
#include <tuple>

#include "grin/control.h"

namespace grin {
#if GRIN_AUDIT
    inline namespace audit {
#else
    inline namespace boundary {
#endif

        // Fixed-width native parameters. The general argument API handles variable fields.
        // Repetition is flat on the wire. std::array adds OSC brackets.
        template <class T, std::size_t N>
        struct repeat {
            std::array<T, N> values;
        };
        namespace detail {
            constexpr char wire(float) noexcept {
                return 'f';
            }
            constexpr char wire(std::int32_t) noexcept {
                return 'i';
            }
            constexpr char wire(bool) noexcept {
                return 'T';
            }
            inline argument native(float x) noexcept {
                word raw{};
                std::memcpy(&raw, &x, sizeof(x));
                return {'f', raw, {}};
            }
            inline argument native(std::int32_t x) noexcept {
                return {'i', static_cast<word>(x), {}};
            }
            inline argument native(bool x) noexcept {
                return {x ? 'T' : 'F', 0, {}};
            }
            template <class T>
            inline constexpr bool scalar =
                std::is_same_v<T, float> || std::is_same_v<T, std::int32_t> || std::is_same_v<T, bool>;

            template <class T>
            struct fields {
                static_assert(scalar<T>, "GRIN unsupported native field");
                static constexpr std::size_t count   = 1;
                static constexpr std::size_t payload = std::is_same_v<T, bool> ? 0 : 4;
                static constexpr void        signature(byte* tags, std::size_t& i) noexcept {
                    tags[i++] = static_cast<byte>(wire(T{}));
                }
                static void emit(argument* out, std::size_t& i, T value) noexcept {
                    out[i++] = native(value);
                }
            };
            template <class T, std::size_t N, bool Brackets>
            struct sequence {
                static_assert(N <= 32, "GRIN oversized repetition");
                static constexpr std::size_t count = N * fields<T>::count + (Brackets ? 2U : 0U);
                static_assert(count <= 32 && fields<T>::count > 0, "GRIN invalid repetition");
                static constexpr std::size_t payload = N * fields<T>::payload;
                static constexpr void        signature(byte* tags, std::size_t& i) noexcept {
                    if constexpr (Brackets) {
                        tags[i++] = '[';
                    }
                    for (std::size_t j = 0; j < N; ++j) {
                        fields<T>::signature(tags, i);
                    }
                    if constexpr (Brackets) {
                        tags[i++] = ']';
                    }
                }
                static void emit(argument* out, std::size_t& i, const std::array<T, N>& values) noexcept {
                    if constexpr (Brackets) {
                        out[i++] = {'[', 0, {}};
                    }
                    for (const auto& value : values) {
                        fields<T>::emit(out, i, value);
                    }
                    if constexpr (Brackets) {
                        out[i++] = {']', 0, {}};
                    }
                }
            };
            template <class T, std::size_t N>
            struct fields<std::array<T, N>> : sequence<T, N, true> {};
            template <class T, std::size_t N>
            struct fields<repeat<T, N>> : sequence<T, N, false> {
                static void emit(argument* out, std::size_t& i, const repeat<T, N>& value) noexcept {
                    sequence<T, N, false>::emit(out, i, value.values);
                }
            };
            template <class... T>
            struct fields<std::tuple<T...>> {
                static constexpr std::size_t count = (0U + ... + fields<T>::count);
                static_assert(count <= 32, "GRIN too many tags");
                static constexpr std::size_t payload = (0U + ... + fields<T>::payload);
                static constexpr void        signature([[maybe_unused]] byte* tags, std::size_t& i) noexcept {
                    (fields<T>::signature(tags, i), ...);
                }
                static void emit([[maybe_unused]] argument* out, std::size_t& i,
                                 const std::tuple<T...>& value) noexcept {
                    std::apply([&](const auto&... v) noexcept { (fields<T>::emit(out, i, v), ...); }, value);
                }
            };
            // Shared encoding for explicit methods and writers bound to a local declaration.
            template <class... Types>
            struct native_message {
                using layout = fields<std::tuple<Types...>>;
                struct tag_list {
                    std::array<byte, layout::count + 1> data{};
                    constexpr tag_list() noexcept {
                        std::size_t i = 0;
                        layout::signature(data.data(), i);
                    }
                };
                static constexpr auto tags = tag_list{}.data;
                static_assert(detail::signature({tags.data(), layout::count}), "GRIN invalid signature depth");
                static result write(storage dest, bytes path, bytes& out, const Types&... values) noexcept {
                    std::array<argument, layout::count> data{};
                    [[maybe_unused]] std::size_t        i = 0;
                    (fields<Types>::emit(data.data(), i, values), ...);
                    return encode(dest, path, data.data(), data.size(), out);
                }
            };
        } // namespace detail
        template <auto& Path, class... Types>
        struct method {
            using layout = detail::fields<std::tuple<Types...>>;
            // An array reference proves storage and gives the extent. A pointer's
            // size would describe the pointer itself, not the OSC address.
            static_assert(std::is_array_v<std::remove_reference_t<decltype(Path)>>,
                          "GRIN method path requires an array");
            static constexpr bytes path{Path, sizeof(Path) - 1U};
            static_assert(Path[sizeof(Path) - 1U] == 0 && detail::literal_text(path), "GRIN invalid path");
            using tag_list                    = typename detail::native_message<Types...>::tag_list;
            static constexpr auto        tags = detail::native_message<Types...>::tags;
            static constexpr std::size_t size =
                field_extent<sizeof(Path)>::padded + field_extent<layout::count + 2U>::padded + layout::payload;
            static constexpr descriptor describe() noexcept {
                return {path, {tags.data(), layout::count}, operation::invoke};
            }
            template <class... Values>
            [[nodiscard]] static result write(storage dest, bytes& out, const Values&... values) noexcept {
                static_assert(std::is_same_v<method, method<Path, Values...>>, "GRIN signature mismatch");
                return detail::native_message<Types...>::write(dest, path, out, values...);
            }
        };
        // Owned path spelling. Support stable by-value composition during constant evaluation.
        struct name {
            std::array<byte, 64> data{};
            std::size_t          used{};
            constexpr bool       append(byte c) noexcept {
                if (used >= data.size()) {
                    used = data.size() + 1U;
                    return false;
                }
                data[used++] = c;
                return true;
            }
            template <std::size_t N>
            constexpr name child(const char (&part)[N]) const noexcept {
                if (N < 2 || part[N - 1] != 0) {
                    name invalid{};
                    invalid.used = invalid.data.size() + 1;
                    return invalid;
                }
                name n = *this;
                if (!n.append('/')) {
                    return n;
                }
                for (std::size_t i = 0; i + 1U < N; ++i) {
                    if (part[i] == '/' || !n.append(static_cast<byte>(part[i]))) {
                        n.used = n.data.size() + 1U;
                        break;
                    }
                }
                return n;
            }
            constexpr name indexed(word index) const noexcept {
                name n = *this;
                if (!n.append('/')) {
                    return n;
                }
                word divisor = 1;
                while (index / divisor >= 10U) {
                    divisor *= 10U;
                }
                while (divisor) {
                    if (!n.append(static_cast<byte>('0' + (index / divisor) % 10U))) {
                        break;
                    }
                    divisor /= 10U;
                }
                return n;
            }
            constexpr bytes view() const& noexcept {
                return used <= data.size() ? bytes{data.data(), used} : bytes{};
            }
            bytes view() const&& = delete;
        };
    } // inline namespace
} // namespace grin
#endif // GRIN_SCHEMA_H
