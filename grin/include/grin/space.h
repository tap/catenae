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
        // Capabilities published by the owner. The caller still authorizes each peer.
        enum class access : byte { read = 1, write = 2, observe = 4 };
        constexpr access operator|(access a, access b) noexcept {
            return static_cast<access>(static_cast<byte>(a) | static_cast<byte>(b));
        }
        template <std::size_t A, std::size_t T>
        constexpr space<1> leaf(const char (&part)[A], const char (&types)[T], operation role, access flags) noexcept {
            constexpr auto all = access::read | access::write | access::observe;
            static_assert(T <= 33, "GRIN too many tags");
            if (types[T - 1] != 0 || (flags | all) != all) {
                return {{}, false};
            }
            const auto has = [flags](access flag) { return (flags | flag) == flags; };
            space<1>   table{};
            auto&      entry = table.entries[0];
            entry = {name{}.child(part), {}, T - 1, role, has(access::read), has(access::write), has(access::observe)};
            for (std::size_t i = 0; i < T - 1; ++i) {
                entry.tags[i] = static_cast<byte>(types[i]);
            }
            return table;
        }
        // Retain existing source callers while keeping a single validation path.
        template <std::size_t A, std::size_t T>
        constexpr space<1> leaf(const char (&part)[A], const char (&types)[T], operation role, bool read, bool write,
                                bool notify) noexcept {
            return leaf(part, types, role,
                        (read ? access::read : access{}) | (write ? access::write : access{})
                            | (notify ? access::observe : access{}));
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

        // A static writer derives its address from one leaf. Native arguments must
        // reproduce the declared signature, including OSC array brackets.
        template <auto& Declaration, std::size_t Slot>
        struct writer_for {
            static_assert(Slot < declared<Declaration>::count, "GRIN writer slot out of bounds");

          private:
            static constexpr auto& entry = Declaration.entries[Slot];
            static_assert(entry.writable, "GRIN writer needs a writable leaf");
            // A pointer into the original table would retain all its unused siblings.
            template <std::size_t N, std::size_t Capacity>
            static constexpr auto copy(const std::array<byte, Capacity>& source) noexcept {
                std::array<byte, N + 1> result{};
                for (std::size_t i = 0; i < N; ++i) {
                    result[i] = source[i];
                }
                return result;
            }
            static constexpr auto address   = copy<entry.address.used>(entry.address.data);
            static constexpr auto signature = copy<entry.used>(entry.tags);
            struct extent {
                std::size_t bytes;
                bool        supported;
            };
            static constexpr extent payload() noexcept {
                std::size_t total = 0;
                for (std::size_t i = 0; i < entry.used; ++i) {
                    switch (entry.tags[i]) {
                    case 'i':
                    case 'f':
                        total += 4;
                        break;
                    case 'T':
                    case 'F':
                    case '[':
                    case ']':
                        break;
                    default:
                        return {0, false};
                    }
                }
                return {total, true};
            }
            static_assert(payload().supported, "GRIN writer needs native fields");
            template <class Message>
            static constexpr bool matches() noexcept {
                if (Message::layout::count != entry.used) {
                    return false;
                }
                for (std::size_t i = 0; i < entry.used; ++i) {
                    const auto tag = entry.tags[i];
                    if (Message::tags[i] != (tag == 'F' ? 'T' : tag)) {
                        return false;
                    }
                }
                return true;
            }

          public:
            static constexpr bytes       path{address.data(), entry.address.used};
            static constexpr std::size_t size =
                field_extent<path.size + 1>::padded + field_extent<entry.used + 2>::padded + payload().bytes;
            static constexpr descriptor describe() noexcept {
                return {path, {signature.data(), entry.used}, entry.role};
            }
            template <class... Values>
            [[nodiscard]] static result write(storage dest, bytes& out, const Values&... values) noexcept {
                using packet = detail::native_message<Values...>;
                static_assert(matches<packet>(), "GRIN writer signature mismatch");
                return packet::write(dest, path, out, values...);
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
