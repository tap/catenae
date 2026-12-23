// Copyright 2026 Timothy Place
#ifndef GRIN_REMOTE_H
#define GRIN_REMOTE_H
#include "grin/session.h"
namespace grin {
#if GRIN_AUDIT
    inline namespace audit {
#else
    inline namespace boundary {
#endif
        enum class intent : byte { get, set, watch };

        // A request owns only the operation. The caller supplies the control,
        // deadline and output buffer at submission, including when forwarding.
        class request {
            intent m_kind;
            float  m_input;
            constexpr request(intent kind, float input) noexcept
            : m_kind(kind)
            , m_input(input) {}
            friend constexpr request get() noexcept;
            friend constexpr request watch() noexcept;
            template <class T>
            friend constexpr std::enable_if_t<std::is_same_v<T, float>, request> set(T) noexcept;
            template <std::size_t>
            friend class remote;
            template <std::size_t>
            friend class reply_map;
        };
        [[nodiscard]] constexpr request get() noexcept {
            return {intent::get, 0.F};
        }
        [[nodiscard]] constexpr request watch() noexcept {
            return {intent::watch, 0.F};
        }
        // Deduce the argument so a braced initializer cannot silently supply zero.
        template <class T>
        [[nodiscard]] constexpr std::enable_if_t<std::is_same_v<T, float>, request> set(T value) noexcept {
            return {intent::set, value};
        }

        struct binding {
            word           peer;
            word           session;
            constexpr bool accepts(binding b) const noexcept {
                return peer && session && b.peer == peer && b.session == session;
            }
        };
        struct ticket {
            binding        link;
            word           id;
            constexpr bool accepts(ticket t) const noexcept {
                return id && id == t.id && link.accepts(t.link);
            }
        };
        struct observation {
            ticket   request;
            snapshot value;
            time_tag received;
        };
        namespace detail {
            template <std::size_t N>
            constexpr bytes route(const byte (&p)[N]) noexcept {
                return {p, N - 1};
            }
            struct response {
                word  id;
                bytes target;
                word  revision;
                float value;
            };
            inline bool unpack(const message& m, response& out) noexcept {
                constexpr byte signature[] = "isif";
                if (!equal(m.tags, route(signature))) {
                    return false;
                }
                arguments it{m};
                argument  id{}, path{}, revision{}, v{};
                if (!it.next(id) || !it.next(path) || !it.next(revision) || !it.next(v)) {
                    return false;
                }
                if (!id.bits || id.bits > 0x7fffffffU || revision.bits > 0x7fffffffU
                    || (v.bits & 0x7f800000U) == 0x7f800000U) {
                    return false;
                }
                const auto bits = static_cast<word>(v.bits);
                float      value{};
                std::memcpy(&value, &bits, sizeof(value));
                out = {static_cast<word>(id.bits), path.data, static_cast<word>(revision.bits), value};
                return true;
            }
        } // namespace detail
        // Bind to one authorized, immutable catalogue for the lifetime of this object.
        // Return encoded bytes to the caller. An incoming notification never sends.
        template <std::size_t Capacity>
        class remote {
            template <std::size_t>
            friend class reply_map;
            struct pending {
                intent       kind;
                parameter    spec;
                subscription state;
                time_tag     until;
                float        expected;
            };
            binding                       m_link;
            word                          m_serial{};
            std::array<pending, Capacity> m_pending{};
            static control_result         accept(pending& p, bytes path, snapshot next) noexcept {
                constexpr byte first[] = "/grin/snapshot", update[] = "/grin/update", value[] = "/grin/value",
                               accepted[] = "/grin/accepted";
                if (p.kind == intent::watch) {
                    const bool initial = equal(path, detail::route(first));
                    if (!initial && !equal(path, detail::route(update))) {
                        return control_result::invalid;
                    }
                    return p.state.receive(p.state.watch, next, initial);
                }
                if (p.kind == intent::get && !equal(path, detail::route(value))) {
                    return control_result::invalid;
                }
                if (p.kind == intent::set
                    && (!equal(path, detail::route(accepted)) || differs(next.value, p.expected))) {
                    return control_result::invalid;
                }
                p.until = 0;
                return control_result::ok;
            }
            pending* find(word id, time_tag now) noexcept {
                for (auto& p : m_pending) {
                    if (p.until > now && p.state.watch == id) {
                        return &p;
                    }
                }
                return nullptr;
            }

          public:
            remote(const remote&)            = delete;
            remote& operator=(const remote&) = delete;
            explicit constexpr remote(binding link) noexcept
            : m_link(link) {}
            [[nodiscard]] outcome submit(request op, const parameter& spec, time_tag now, time_tag until, storage dest,
                                         bytes& out, ticket& assigned) noexcept {
                return submit(op.m_kind, spec, op.m_input, now, until, dest, out, assigned);
            }
            // Dynamic translators can still provide a runtime intent and input.
            [[nodiscard]] outcome submit(intent kind, const parameter& spec, float input, time_tag now, time_tag until,
                                         storage dest, bytes& out, ticket& assigned) noexcept {
                if (kind > intent::watch || !m_link.accepts(m_link) || !valid(spec)) {
                    return outcome::rejected;
                }
                if (until <= now || m_serial == 0x7fffffffU) {
                    return outcome::expired;
                }
                if (kind == intent::set && (!spec.writable || !finite(input))) {
                    return outcome::denied;
                }
                pending* slot = nullptr;
                for (auto& p : m_pending) {
                    if (p.until <= now) {
                        slot = &p;
                        break;
                    }
                }
                if (!slot) {
                    return outcome::busy;
                }
                constexpr byte get_path[] = "/grin/get", set_path[] = "/grin/set", watch_path[] = "/grin/watch";
                const auto     path     = kind == intent::watch ? detail::route(watch_path)
                                          : kind == intent::set ? detail::route(set_path)
                                                                : detail::route(get_path);
                const word     id       = m_serial + 1;
                const argument args[]   = {{'i', id, {}}, {'s', 0, spec.path}, detail::native(input)};
                float          expected = input;
                if (kind == intent::set && (input < spec.minimum || input > spec.maximum)) {
                    if (spec.policy != range_policy::clamp) {
                        return outcome::rejected;
                    }
                    expected = input < spec.minimum ? spec.minimum : spec.maximum;
                }
                if (!encode(dest, path, args, kind == intent::set ? 3U : 2U, out)) {
                    return outcome::no_space;
                }
                *slot    = {kind, spec, {{m_link.session, 0, 0.F}, id, false, false}, until, expected};
                assigned = {m_link, id};
                m_serial = id;
                return outcome::ok;
            }
            [[nodiscard]] control_result receive(binding source, time_tag now, const message& m,
                                                 observation& out) noexcept {
                if (!m_link.accepts(source)) {
                    return control_result::denied;
                }
                detail::response data{};
                if (!detail::unpack(m, data)) {
                    return control_result::invalid;
                }
                auto* p = find(data.id, now);
                if (!p) {
                    return control_result::stale;
                }
                if (!equal(p->spec.path, data.target) || data.value < p->spec.minimum || data.value > p->spec.maximum) {
                    return control_result::invalid;
                }
                const snapshot next{source.session, data.revision, data.value};
                const auto     result_code = accept(*p, m.path, next);
                if (result_code == control_result::ok) {
                    out = {{source, data.id}, next, now};
                }
                return result_code;
            }
            [[nodiscard]] outcome unwatch(ticket t, time_tag now, storage dest, bytes& out) noexcept {
                if (!m_link.accepts(t.link)) {
                    return outcome::denied;
                }
                auto* p = find(t.id, now);
                if (!p || p->kind != intent::watch) {
                    return outcome::expired;
                }
                constexpr byte end[] = "/grin/unwatch";
                const argument id{'i', t.id, {}};
                if (!encode(dest, detail::route(end), &id, 1, out)) {
                    return outcome::no_space;
                }
                p->until = 0;
                return outcome::ok;
            }
        };

        // One serialized upstream remote owns all IDs, including local requests.
        // Authorize and deduplicate downstream at ingress. Retry the original bytes.
        template <std::size_t Capacity>
        class reply_map {
            struct entry {
                ticket   down;
                ticket   up;
                time_tag expires;
            };
            std::array<entry, Capacity> m_routes{};
            binding                     m_upstream;
            word                        m_high{};

          public:
            reply_map(const reply_map&)            = delete;
            reply_map& operator=(const reply_map&) = delete;
            explicit constexpr reply_map(binding upstream) noexcept
            : m_upstream(upstream) {}
            template <std::size_t Pending>
            [[nodiscard]] outcome forward(remote<Pending>& client, ticket down, request op, const parameter& spec,
                                          time_tag now, time_tag until, storage dest, bytes& out,
                                          ticket& assigned) noexcept {
                return forward(client, down, op.m_kind, spec, op.m_input, now, until, dest, out, assigned);
            }
            template <std::size_t Pending>
            [[nodiscard]] outcome forward(remote<Pending>& client, ticket down, intent kind, const parameter& spec,
                                          float input, time_tag now, time_tag until, storage dest, bytes& out,
                                          ticket& assigned) noexcept {
                if (!down.accepts(down) || down.id > 0x7fffffffU || !m_upstream.accepts(client.m_link)) {
                    return outcome::denied;
                }
                // A reset serial would permit reuse of an earlier forwarded ticket.
                if (until <= now || client.m_serial < m_high) {
                    return outcome::expired;
                }
                entry* slot = nullptr;
                for (auto& r : m_routes) {
                    if (r.expires <= now) {
                        slot = &r;
                    }
                    else if (r.down.accepts(down)) {
                        return outcome::conflict;
                    }
                }
                if (!slot) {
                    return outcome::busy;
                }
                // Capacity is settled before submit. No fallible work follows success.
                const auto status = client.submit(kind, spec, input, now, until, dest, out, assigned);
                if (status == outcome::ok) {
                    *slot  = {down, assigned, until};
                    m_high = assigned.id;
                }
                return status;
            }
            [[nodiscard]] bool reverse(ticket from, time_tag now, ticket& out, bool terminal = true) noexcept {
                for (auto& r : m_routes) {
                    if (r.expires > now && r.up.accepts(from)) {
                        out = r.down;
                        if (terminal) {
                            r.expires = 0;
                        }
                        return true;
                    }
                }
                return false;
            }
            void disconnect(binding downstream) noexcept {
                for (auto& r : m_routes) {
                    if (r.down.link.accepts(downstream)) {
                        r.expires = 0;
                    }
                }
            }
        };
    }
} // namespace grin
#endif
