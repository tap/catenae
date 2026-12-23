// Copyright 2026 Timothy Place
#ifndef GRIN_INTERFACE_H
#define GRIN_INTERFACE_H
#include <array>

#include "grin/literal.h"
#include "grin/osc.h"

namespace grin {
#if GRIN_AUDIT
    inline namespace audit {
#else
    inline namespace boundary {
#endif

        enum class operation : byte { invoke, parameter, observation };
        struct descriptor {
            bytes     path;
            bytes     signature;
            operation role;
        };
        constexpr bool equal(bytes a, bytes b) noexcept {
            if (a.size != b.size) {
                return false;
            }
            for (std::size_t i = 0; i < a.size; ++i) {
                if (a.data[i] != b.data[i]) {
                    return false;
                }
            }
            return true;
        }
        namespace detail {
            constexpr bool signature(bytes tags) noexcept {
                if (tags.size > 32) {
                    return false;
                }
                unsigned depth = 0;
                for (std::size_t i = 0; i < tags.size; ++i) {
                    switch (tags.data[i]) {
                    case '[':
                        if (++depth > 4) {
                            return false;
                        }
                        break;
                    case ']':
                        if (!depth) {
                            return false;
                        }
                        --depth;
                        break;
                    case 'i':
                    case 'f':
                    case 's':
                    case 'b':
                    case 'h':
                    case 't':
                    case 'd':
                    case 'S':
                    case 'c':
                    case 'r':
                    case 'm':
                    case 'T':
                    case 'F':
                    case 'N':
                    case 'I':
                        break;
                    default:
                        return false;
                    }
                }
                return depth == 0;
            }
            constexpr bool space(const descriptor* nodes, std::size_t count) noexcept {
                if (count && !nodes) {
                    return false;
                }
                for (std::size_t i = 0; i < count; ++i) {
                    if (nodes[i].role > operation::observation || !literal(nodes[i].path)
                        || !signature(nodes[i].signature)) {
                        return false;
                    }
                    for (std::size_t j = 0; j < i; ++j) {
                        if (equal(nodes[i].path, nodes[j].path)) {
                            return false;
                        }
                    }
                }
                return true;
            }
        } // namespace detail
        constexpr bool valid_signature(bytes tags) noexcept {
            return (!tags.size || tags.data != nullptr) && detail::signature(tags);
        }
        constexpr bool valid_space(const descriptor* nodes, std::size_t count) noexcept {
            if (count && !nodes) {
                return false;
            }
            for (std::size_t i = 0; i < count; ++i) {
                if (nodes[i].signature.size && !nodes[i].signature.data) {
                    return false;
                }
            }
            return detail::space(nodes, count);
        }
        template <auto& Nodes>
        struct catalogue {
            static constexpr std::size_t count = Nodes.size();
            // Constant evaluation rejects dereferencing null for nonempty signatures.
            static_assert(detail::space(Nodes.data(), count), "GRIN invalid or ambiguous declarations");
            static constexpr auto& nodes = Nodes;
        };

        enum class resolution : byte { ok, unknown, invalid, incompatible, full };
        struct matches {
            std::size_t* indices;
            std::size_t  capacity;
            std::size_t  used;
        };
        // Requires an immutable validated space and a decoded message.
        [[nodiscard]] resolution resolve(const descriptor* nodes, std::size_t count, const message& m,
                                         matches& out) noexcept;

    } // inline namespace
} // namespace grin
#endif // GRIN_INTERFACE_H
