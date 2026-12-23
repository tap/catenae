// Copyright 2026 Timothy Place
#ifndef GRIN_SPACE_H
#define GRIN_SPACE_H
#include "grin/schema.h"

namespace grin {
#if GRIN_AUDIT
    inline namespace audit {
#else
    inline namespace boundary {
#endif
        // Self-contained paths. All views into the table expire when its owner moves.
        struct node {
            name                 address;
            std::array<byte, 32> tags;
            std::size_t          used;
            operation            role;
            bool                 readable;
            bool                 writable;
            bool                 observable;
            constexpr descriptor describe() const& noexcept {
                return {address.view(), {tags.data(), used}, role};
            }
            descriptor describe() const&& = delete;
        };
        namespace detail {
            constexpr name join(name prefix, const name& suffix) noexcept {
                if (suffix.used > suffix.data.size()) {
                    return suffix;
                }
                for (std::size_t i = 0; i < suffix.used; ++i) {
                    prefix.append(suffix.data[i]);
                }
                return prefix;
            }
        } // namespace detail
        template <std::size_t N>
        struct space {
            static constexpr std::size_t count = N;
            std::array<node, N>          entries{};
            bool                         complete = true;
            constexpr bool               valid() const noexcept {
                if (!complete) {
                    return false;
                }
                for (std::size_t i = 0; i < N; ++i) {
                    const auto& n = entries[i];
                    const auto  d = n.describe();
                    if (n.role > operation::observation || !detail::literal_text(d.path)
                        || !detail::signature(d.signature)) {
                        return false;
                    }
                    if (!n.readable && !n.writable && !n.observable) {
                        return false;
                    }
                    if (n.role == operation::invoke && (n.readable || n.observable)) {
                        return false;
                    }
                    if (n.role == operation::observation && n.writable) {
                        return false;
                    }
                    for (std::size_t j = 0; j < i; ++j) {
                        if (equal(entries[j].address.view(), d.path)) {
                            return false;
                        }
                    }
                }
                return true;
            }
            constexpr void describe(std::array<descriptor, N>& out) const& noexcept {
                for (std::size_t i = 0; i < N; ++i) {
                    out[i] = entries[i].describe();
                }
            }
            void describe(std::array<descriptor, N>&) const&& = delete;
            template <std::size_t M>
            constexpr void add(name prefix, const space<M>& branch, std::size_t& pos) noexcept {
                if (pos > N || M > N - pos || !branch.complete
                    || (prefix.used && !detail::literal_text(prefix.view()))) {
                    complete = false;
                    return;
                }
                for (const auto& entry : branch.entries) {
                    entries[pos]           = entry;
                    entries[pos++].address = detail::join(prefix, entry.address);
                }
            }
        };
        template <std::size_t A, std::size_t T>
        constexpr space<1> leaf(const char (&part)[A], const char (&types)[T], operation role, bool read, bool write,
                                bool notify) noexcept {
            static_assert(T <= 33, "GRIN too many tags");
            // Reject a missing terminator before constructing a usable node. A
            // caller can pass the entries alone to a dynamic registry.
            if (types[T - 1] != 0) {
                return {{}, false};
            }
            space<1> table{};
            auto&    entry = table.entries[0];
            entry          = {name{}.child(part), {}, T - 1, role, read, write, notify};
            for (std::size_t i = 0; i < T - 1; ++i) {
                entry.tags[i] = static_cast<byte>(types[i]);
            }
            return table;
        }
        template <std::size_t... N>
        constexpr space<(0U + ... + N)> compose(const space<N>&... branches) noexcept {
            space<(0U + ... + N)>        table{};
            [[maybe_unused]] std::size_t pos = 0;
            (table.add({}, branches, pos), ...);
            return table;
        }
        template <std::size_t A, std::size_t... N>
        constexpr space<(0U + ... + N)> group(const char (&part)[A], const space<N>&... branches) noexcept {
            space<(0U + ... + N)> table{};
            const auto            prefix     = name{}.child(part);
            table.complete                   = detail::literal_text(prefix.view());
            [[maybe_unused]] std::size_t pos = 0;
            (table.add(prefix, branches, pos), ...);
            return table;
        }
        template <std::size_t Count, std::size_t A, std::size_t N>
        constexpr space<Count * N> indexed(const char (&part)[A], word origin, const space<N>& branch) noexcept {
            static_assert(Count <= 0xffffffffU && (!N || Count <= std::numeric_limits<std::size_t>::max() / N));
            space<Count * N> table{};
            const auto       prefix = name{}.child(part);
            table.complete          = detail::literal_text(prefix.view()) && branch.complete
                             && (!Count || Count - 1U <= 0xffffffffU - origin);
            std::size_t pos = 0;
            if (table.complete && N) {
                for (std::size_t i = 0; i < Count; ++i) {
                    table.add(prefix.indexed(origin + static_cast<word>(i)), branch, pos);
                }
            }
            return table;
        }
        template <auto& Declaration>
        struct declared {
            static_assert(Declaration.valid(), "GRIN invalid space");
            static constexpr auto         count = Declaration.count;
            std::array<descriptor, count> nodes{};
            constexpr declared() noexcept {
                Declaration.describe(nodes);
            }
        };

        // Owner-serialized publication and acquisition. Leases may be read by other
        // threads after external synchronization. Return to the owner before release.
        template <std::size_t Capacity>
        class registry {
            struct bank {
                std::array<node, Capacity> nodes;
                std::size_t                size;
                word                       generation;
                std::size_t                readers;
            };
            std::array<bank, 2> m_banks{};
            std::size_t         m_active{};

          public:
            registry()                           = default;
            registry(const registry&)            = delete;
            registry& operator=(const registry&) = delete;
            class lease {
                friend class registry;
                bank* m_bank{};

              public:
                lease()                        = default;
                lease(const lease&)            = delete;
                lease& operator=(const lease&) = delete;
                ~lease() noexcept {
                    release();
                }
                void release() noexcept {
                    if (m_bank) {
                        --m_bank->readers;
                        m_bank = nullptr;
                    }
                }
                word generation() const noexcept {
                    return m_bank ? m_bank->generation : 0;
                }
                std::size_t size() const noexcept {
                    return m_bank ? m_bank->size : 0;
                }
                const node* at(std::size_t i) const noexcept {
                    return i < size() ? &m_bank->nodes[i] : nullptr;
                }
            };
            bool acquire(lease& out) noexcept {
                auto& b = m_banks[m_active];
                if (out.m_bank || !b.generation || b.readers == std::numeric_limits<std::size_t>::max()) {
                    return false;
                }
                ++b.readers;
                out.m_bank = &b;
                return true;
            }
            word generation() const noexcept {
                return m_banks[m_active].generation;
            }
            // Preserve construction failure, including for a zero-entry space.
            // The node overload handles validation and uniqueness in one pass.
            template <std::size_t N>
            bool publish(const space<N>& table) noexcept {
                return table.complete && publish(table.entries.data(), N);
            }
            bool publish(const node* nodes, std::size_t count) noexcept {
                auto& next = m_banks[1U - m_active];
                if (next.readers || count > Capacity || (count && !nodes) || generation() == 0xffffffffU) {
                    return false;
                }
                for (std::size_t i = 0; i < count; ++i) {
                    if (!space<1>{{nodes[i]}, true}.valid()) {
                        return false;
                    }
                    for (std::size_t j = 0; j < i; ++j) {
                        if (equal(nodes[i].address.view(), nodes[j].address.view())) {
                            return false;
                        }
                    }
                    next.nodes[i] = nodes[i];
                }
                next.size       = count;
                next.generation = generation() + 1U;
                m_active        = 1U - m_active;
                return true;
            }
        };
    }
} // namespace grin
#endif
