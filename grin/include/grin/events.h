// Copyright 2026 Timothy Place
#ifndef GRIN_EVENTS_H
#define GRIN_EVENTS_H
#include <array>
#include <limits>

#include "grin/osc.h"

namespace grin {
#if GRIN_AUDIT
    inline namespace audit {
#else
    inline namespace boundary {
#endif
        struct arrival {
            std::uint64_t frame;
            word          epoch;
        };
        struct deadline {
            std::uint64_t frame;
            word          epoch;
        };
        struct mapping {
            time_tag      anchor;
            deadline      origin;
            word          rate;
            std::uint64_t expires;
        };
        enum class timing : byte { ok, late, stale, range, full, sealed, invalid };
        struct conversion {
            timing   code;
            deadline due;
        };

        // The application selects one unambiguous NTP era. No latency on absolute dates.
        constexpr conversion at(time_tag stamp, const mapping& clock, arrival now, word latency) noexcept {
            constexpr auto maximum = std::numeric_limits<std::uint64_t>::max();
            if (stamp == immediate) {
                if (maximum - now.frame < latency) {
                    return {timing::range, {}};
                }
                return {timing::ok, {now.frame + latency, now.epoch}};
            }
            if (clock.origin.epoch != now.epoch || now.frame > clock.expires || now.frame < clock.origin.frame) {
                return {timing::stale, {}};
            }
            if (!clock.rate || clock.rate > 192000U) {
                return {timing::invalid, {}};
            }
            if (stamp < clock.anchor) {
                return {timing::late, {now.frame, now.epoch}};
            }
            const auto delta = stamp - clock.anchor;
            if (delta > (time_tag{8} << 32U)) {
                return {timing::range, {}};
            }
            const auto extra = (delta * clock.rate + 0xffffffffU) >> 32U;
            if (maximum - clock.origin.frame < extra) {
                return {timing::range, {}};
            }
            const auto frame = clock.origin.frame + extra;
            if (frame < now.frame) {
                return {timing::late, {now.frame, now.epoch}};
            }
            return {timing::ok, {frame, now.epoch}};
        }

        // Single-owner preparation. Publish only sealed copies. One group per payload.
        template <class Payload, std::size_t Capacity, std::size_t Urgent>
        struct window {
            static_assert(Capacity > 0 && Urgent <= Capacity);
            static_assert(std::is_trivial_v<Payload> && std::is_standard_layout_v<Payload>);
            struct entry {
                word    offset;
                word    source;
                Payload payload;
            };
            struct plan {
                deadline                    start;
                word                        frames;
                std::array<entry, Capacity> entries;
                std::size_t                 used;
            };
            plan        pending;
            std::size_t ordinary;
            bool        closed;

            [[nodiscard]] timing commit(deadline due, word source, const Payload& data, bool urgent = false) noexcept {
                if (closed) {
                    return timing::sealed;
                }
                if (due.epoch != pending.start.epoch) {
                    return timing::stale;
                }
                if (due.frame < pending.start.frame) {
                    return timing::late;
                }
                const auto offset = due.frame - pending.start.frame;
                if (offset >= pending.frames) {
                    return timing::range;
                }
                if (pending.used >= Capacity || (!urgent && ordinary >= Capacity - Urgent)) {
                    return timing::full;
                }
                // The caller may reuse a pending payload. Capture it before moving any entries.
                const entry next{static_cast<word>(offset), source, data};
                auto        i = pending.used;
                while (i) {
                    const auto& before = pending.entries[i - 1U];
                    if (before.offset < offset || (before.offset == offset && before.source <= source)) {
                        break;
                    }
                    pending.entries[i] = before;
                    --i;
                }
                pending.entries[i] = next;
                ++pending.used;
                if (!urgent) {
                    ++ordinary;
                }
                return timing::ok;
            }
            [[nodiscard]] timing seal(plan& out) noexcept {
                if (closed) {
                    return timing::sealed;
                }
                if (!pending.frames
                    || pending.start.frame > std::numeric_limits<std::uint64_t>::max() - (pending.frames - 1U)) {
                    return timing::range;
                }
                closed = true;
                out    = pending;
                return timing::ok;
            }
            // Caller supplies adjacent non-overlapping blocks. One callback per whole group.
            template <class Apply>
            [[nodiscard]] static timing visit(const plan& p, deadline first, word frames, Apply apply) noexcept {
                static_assert(std::is_nothrow_invocable_v<Apply&, word, const Payload&>);
                if (p.start.epoch != first.epoch) {
                    return timing::stale;
                }
                for (std::size_t i = 0; i < p.used; ++i) {
                    const auto& item = p.entries[i];
                    const auto  due  = p.start.frame + item.offset;
                    if (due < first.frame) {
                        continue;
                    }
                    if (due - first.frame >= frames) {
                        break;
                    }
                    apply(static_cast<word>(due - first.frame), item.payload);
                }
                return timing::ok;
            }
        };
    } // inline namespace
} // namespace grin
#endif // GRIN_EVENTS_H
