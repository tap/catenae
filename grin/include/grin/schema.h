// Copyright 2026 Timothy Place
#ifndef GRIN_SCHEMA_H
#define GRIN_SCHEMA_H
#include "grin/control.h"

namespace grin {
#if GRIN_AUDIT
    inline namespace audit {
#else
    inline namespace boundary {
#endif

        // Fixed-width native parameters. The general argument API handles variable fields.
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
        } // namespace detail

        template <auto& Path, class... Types>
        struct method {
            static_assert((detail::scalar<Types> && ...), "GRIN unsupported native field");
            static_assert(sizeof...(Types) <= 32, "GRIN too many tags");
            static constexpr bytes path{Path, sizeof(Path) - 1U};
            static_assert(Path[sizeof(Path) - 1U] == 0 && literal(path), "GRIN invalid path");
            static constexpr byte        tags[] = {static_cast<byte>(detail::wire(Types{}))..., 0};
            static constexpr std::size_t size   = field_extent<sizeof(Path)>::padded
                                                + field_extent<sizeof...(Types) + 2U>::padded
                                                + (0U + ... + (std::is_same_v<Types, bool> ? 0U : 4U));
            static constexpr descriptor describe() noexcept {
                return {path, {tags, sizeof...(Types)}, operation::invoke};
            }
            template <class... Values>
            [[nodiscard]] static result write(storage dest, bytes& out, Values... values) noexcept {
                static_assert(std::is_same_v<method, method<Path, Values...>>, "GRIN signature mismatch");
                const std::array<argument, sizeof...(Values)> data{detail::native(values)...};
                return encode(dest, path, data.data(), data.size(), out);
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
