// Copyright 2026 Timothy Place
#ifndef GRIN_SESSION_H
#define GRIN_SESSION_H
#include "grin/schema.h"

namespace grin {
#if GRIN_AUDIT
    inline namespace audit {
#else
    inline namespace boundary {
#endif
        enum class outcome : byte { ok, denied, malformed, conflict, busy, expired, no_space, rejected };

        // One authenticated transport binding, one immutable catalogue, one serialized owner.
        // Request IDs increase within a generation. Unwatch refers to the watch ID.
        template <std::size_t Capacity, std::size_t N>
        class session {
            enum class action : byte { free, get, set, watch, ended };
            struct record {
                action      kind;
                word        id;
                std::size_t index;
                word        bits;
                snapshot    value;
                time_tag    until;
            };
            std::array<record, Capacity> records{};
            word                         identity{};
            word                         generation{};
            word                         high{};
            static outcome               send(const record& r, bytes path, storage dest, bytes& out) noexcept {
                static constexpr byte value[] = "/grin/value", accepted[] = "/grin/accepted", update[] = "/grin/update";
                const bytes           route  = r.kind == action::get ? bytes{value, sizeof(value) - 1}
                                                             : r.kind == action::set ? bytes{accepted, sizeof(accepted) - 1}
                                                                                     : bytes{update, sizeof(update) - 1};
                const argument        args[] = {
                    {'i', r.id, {}}, {'s', 0, path}, {'i', r.value.revision, {}}, detail::native(r.value.value)};
                return encode(dest, route, args, 4, out) ? outcome::ok : outcome::no_space;
            }

          public:
            constexpr session(word peer, word epoch) noexcept
            : identity(peer)
            , generation(epoch) {}
            [[nodiscard]] outcome request(word peer, word epoch, bool allowed, time_tag now, time_tag until,
                                          const std::array<parameter, N>& space, std::array<parameter_state, N>& hosts,
                                          const message& m, storage dest, bytes& out) noexcept {
                if (!allowed || !identity || peer != identity || !generation || epoch != generation)
                    return outcome::denied;
                if (until <= now)
                    return outcome::expired;
                static constexpr byte get[] = "/grin/get", set[] = "/grin/set", watch[] = "/grin/watch",
                                      end[]       = "/grin/unwatch";
                static constexpr byte signature[] = "isf";
                const auto            kind        = equal(m.path, {get, sizeof(get) - 1})       ? action::get
                                                    : equal(m.path, {set, sizeof(set) - 1})     ? action::set
                                                    : equal(m.path, {watch, sizeof(watch) - 1}) ? action::watch
                                                    : equal(m.path, {end, sizeof(end) - 1})     ? action::ended
                                                                                                : action::free;
                if (kind == action::free
                    || !equal(m.tags, {signature, kind == action::ended ? 1U
                                                  : kind == action::set ? 3U
                                                                        : 2U}))
                    return outcome::malformed;
                arguments it{m};
                argument  id{}, path{}, v{};
                if (!it.next(id) || !id.bits || id.bits > 0x7fffffffU)
                    return outcome::malformed;
                if (kind != action::ended && !it.next(path))
                    return outcome::malformed;
                if (kind == action::set && !it.next(v))
                    return outcome::malformed;
                record* slot = nullptr;
                for (auto& r : records) {
                    if (r.kind == action::free || r.until <= now) {
                        slot = &r;
                        continue;
                    }
                    if (r.id != id.bits)
                        continue;
                    if (kind == action::ended && (r.kind == action::watch || r.kind == action::ended)) {
                        r.kind = action::ended;
                        out    = {};
                        return outcome::ok;
                    }
                    if (kind != r.kind || !equal(path.data, space[r.index].path) || v.bits != r.bits)
                        return outcome::conflict;
                    return send(r, path.data, dest, out);
                }
                if (id.bits <= high || kind == action::ended)
                    return outcome::expired;
                if (!slot)
                    return outcome::busy;
                for (std::size_t i = 0; i < N; ++i) {
                    if (!equal(path.data, space[i].path))
                        continue;
                    auto candidate = hosts[i];
                    if (kind == action::set) {
                        const message write{path.data, {signature + 2, 1}, {m.payload.data + m.payload.size - 4, 4}};
                        if (candidate.write(space[i], write, allowed) != control_result::ok)
                            return outcome::rejected;
                    }
                    const record next{kind, static_cast<word>(id.bits), i, static_cast<word>(v.bits), candidate.target,
                                      until};
                    if (send(next, path.data, dest, out) != outcome::ok)
                        return outcome::no_space;
                    high     = next.id;
                    *slot    = next;
                    hosts[i] = candidate;
                    return outcome::ok;
                }
                return outcome::rejected;
            }

            // Poll after each accepted edit. Caller reserves delivery capacity before polling.
            [[nodiscard]] outcome poll(word peer, word epoch, bool allowed, time_tag now, word id,
                                       const std::array<parameter, N>&       space,
                                       const std::array<parameter_state, N>& hosts, storage dest, bytes& out) noexcept {
                if (!allowed || peer != identity || epoch != generation)
                    return outcome::denied;
                for (auto& r : records) {
                    if (r.kind != action::watch || r.id != id || r.until <= now)
                        continue;
                    const auto current = hosts[r.index].target;
                    if (current.revision == r.value.revision) {
                        out = {};
                        return outcome::ok;
                    }
                    auto next  = r;
                    next.value = current;
                    if (send(next, space[r.index].path, dest, out) != outcome::ok)
                        return outcome::no_space;
                    r = next;
                    return outcome::ok;
                }
                return outcome::expired;
            }
        };
    }
} // namespace grin
#endif
