// Copyright 2026 Timothy Place
#ifndef GRIN_LOOKUP_H
#define GRIN_LOOKUP_H
#include "grin/interface.h"
namespace grin {
#if GRIN_AUDIT
    inline namespace audit {
#else
    inline namespace boundary {
#endif
        // Optional sorted indirection. Borrow one already validated immutable space.
        // Slot order in the declaration is unchanged, including for pattern matches.
        template <std::size_t N>
        class lookup {
            using index = std::conditional_t<(N <= 65536U), std::uint16_t, std::size_t>;
            const descriptor*     m_nodes;
            std::array<index, N>  m_order{};
            static constexpr bool less(bytes a, bytes b) noexcept {
                for (std::size_t i = 0; i < a.size && i < b.size; ++i) {
                    if (a.data[i] != b.data[i]) {
                        return a.data[i] < b.data[i];
                    }
                }
                return a.size < b.size;
            }
            constexpr bytes path(std::size_t i) const noexcept {
                return m_nodes[m_order[i]].path;
            }
            constexpr void sift(std::size_t i, std::size_t end) noexcept {
                const auto saved = m_order[i];
                while (i < end / 2) {
                    auto child = i * 2U + 1U;
                    if (child + 1U < end && less(path(child), path(child + 1U))) {
                        ++child;
                    }
                    if (!less(m_nodes[saved].path, path(child))) {
                        break;
                    }
                    m_order[i] = m_order[child];
                    i          = child;
                }
                m_order[i] = saved;
            }

          public:
            explicit constexpr lookup(const descriptor* nodes) noexcept
            : m_nodes(nodes) {
                for (std::size_t i = 0; i < N; ++i) {
                    m_order[i] = static_cast<index>(i);
                }
                for (std::size_t i = N / 2; i > 0; --i) {
                    sift(i - 1U, N);
                }
                for (std::size_t end = N; end > 1; --end) {
                    auto first        = m_order[0];
                    m_order[0]        = m_order[end - 1U];
                    m_order[end - 1U] = first;
                    sift(0, end - 1U);
                }
            }
            [[nodiscard]] resolution find(const message& m, matches& out) const noexcept {
                if (!literal(m.path)) {
                    return resolve(m_nodes, N, m, out);
                }
                if ((out.capacity && !out.indices) || !valid_signature(m.tags)) {
                    return resolution::invalid;
                }
                std::size_t left = 0, right = N;
                while (left < right) {
                    const auto mid = left + (right - left) / 2;
                    if (less(path(mid), m.path)) {
                        left = mid + 1;
                    }
                    else {
                        right = mid;
                    }
                }
                if (left == N || !equal(path(left), m.path)) {
                    return resolution::unknown;
                }
                const auto selected = m_order[left];
                const auto status   = resolve(m_nodes + selected, 1, m, out);
                if (status == resolution::ok) {
                    out.indices[0] = selected;
                }
                return status;
            }
        };
    }
} // namespace grin
#endif
