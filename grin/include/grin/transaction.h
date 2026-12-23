// Copyright 2026 Timothy Place
#ifndef GRIN_TRANSACTION_H
#define GRIN_TRANSACTION_H
#include "grin/control.h"
namespace grin {
#if GRIN_AUDIT
    inline namespace audit {
#else
    inline namespace boundary {
#endif
        struct capability {
            limits         wire;
            std::size_t    bundles;
            std::size_t    destinations;
            constexpr bool receives(const capability& from) const noexcept {
                return wire.packet >= from.wire.packet && wire.address >= from.wire.address
                       && wire.tags >= from.wire.tags && wire.array_depth >= from.wire.array_depth
                       && wire.elements >= from.wire.elements && (wire.extensions || !from.wire.extensions)
                       && (wire.arrays || !from.wire.arrays) && bundles >= from.bundles
                       && destinations >= from.destinations;
            }
        };
        enum class admission : byte { ok, invalid, denied, cross_authority, capacity, mixed_group, incompatible };
        struct permission {
            word authority;
            bool authorized;
        };
        template <std::size_t N>
        struct proposal {
            std::array<parameter_state, N> targets;
            time_tag                       date;
            word                           authority;
            std::size_t                    changes;
        };
        // Single serialized owner. Only the caller publishes an accepted candidate.
        // One proposal represents one direct group. Nested groups need separate plans.
        template <std::size_t N>
        class transaction {
            std::array<descriptor, N>  m_routes;
            std::array<std::size_t, N> m_indices;
            proposal<N>                m_candidate;
            admission                  apply(const message& m, const std::array<parameter, N>& params,
                                             const std::array<permission, N>& access, std::size_t budget) noexcept {
                matches selected{m_indices.data(), N, 0};
                if (resolve(m_routes.data(), N, m, selected) != resolution::ok) {
                    return admission::invalid;
                }
                if (selected.used > budget - m_candidate.changes) {
                    return admission::capacity;
                }
                for (std::size_t i = 0; i < selected.used; ++i) {
                    const auto j = m_indices[i];
                    if (!access[j].authorized || !access[j].authority) {
                        return admission::denied;
                    }
                    if (m_candidate.authority && m_candidate.authority != access[j].authority) {
                        return admission::cross_authority;
                    }
                    m_candidate.authority = access[j].authority;
                    const message concrete{params[j].path, m.tags, m.payload};
                    if (m_candidate.targets[j].write(params[j], concrete, true) != control_result::ok) {
                        return admission::invalid;
                    }
                    ++m_candidate.changes;
                }
                return admission::ok;
            }

          public:
            [[nodiscard]] admission prepare(const traversal& parsed, const std::array<parameter, N>& params,
                                            const std::array<permission, N>&      access,
                                            const std::array<parameter_state, N>& current, std::size_t budget,
                                            proposal<N>& out) noexcept {
                if (!parsed.data || !parsed.used || parsed.used > parsed.capacity) {
                    return admission::invalid;
                }
                static constexpr byte tag = 'f';
                for (std::size_t i = 0; i < N; ++i) {
                    m_routes[i] = {params[i].path, {&tag, 1}, operation::parameter};
                }
                if (!valid_space(m_routes.data(), N)) {
                    return admission::incompatible;
                }
                m_candidate = {current, parsed.data[0].date, 0, 0};
                for (std::size_t i = 0; i < parsed.used; ++i) {
                    const auto& item = parsed.data[i];
                    if (item.depth > 1 || item.group || item.date != m_candidate.date
                        || (parsed.used > 1 && item.depth != 1)) {
                        return admission::mixed_group;
                    }
                    const auto r = apply(item.value, params, access, budget);
                    if (r != admission::ok) {
                        return r;
                    }
                }
                out = m_candidate;
                return admission::ok;
            }
        };
    }
} // namespace grin
#endif
