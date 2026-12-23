// Copyright 2026 Timothy Place
#ifndef GRIN_INTEGRATION_CALENDAR_H
#define GRIN_INTEGRATION_CALENDAR_H

#include "grin/events.h"

namespace reference {
    using grin::arrival;
    using grin::conversion;
    using grin::deadline;
    using grin::time_tag;
    using grin::timing;
    using grin::word;

    // One explicit era. Rates through 192 kHz, with denominator up to 10,000.
    // Caller owns the tolerance and the age limit of each synchronized observation.
    struct clock_sample {
        time_tag      anchor;
        deadline      origin;
        word          era;
        word          numerator;
        word          denominator;
        word          uncertainty;
        std::uint64_t expires;
    };

    constexpr conversion locate(const clock_sample& sample, word era, time_tag date, arrival now,
                                word tolerance) noexcept {
        if (sample.era != era || sample.origin.epoch != now.epoch || sample.uncertainty > tolerance
            || now.frame < sample.origin.frame || now.frame > sample.expires) {
            return {timing::stale, {}};
        }
        if (date == grin::immediate || !sample.numerator || !sample.denominator || sample.denominator > 10000U
            || sample.numerator > 192000U * sample.denominator) {
            return {timing::invalid, {}};
        }
        if (date < sample.anchor) {
            return {timing::late, {now.frame, now.epoch}};
        }
        // Multiplying two 32-bit factors always fits. Keep the low limb for exact ceiling.
        const auto delta = date - sample.anchor;
        const auto frac  = (delta & 0xffffffffU) * sample.numerator;
        const auto whole = (delta >> 32U) * sample.numerator + (frac >> 32U);
        const auto extra = whole / sample.denominator
                           + static_cast<unsigned>(whole % sample.denominator != 0 || (frac & 0xffffffffU) != 0);
        if (extra > std::numeric_limits<std::uint64_t>::max() - sample.origin.frame) {
            return {timing::range, {}};
        }
        const auto frame = sample.origin.frame + extra;
        if (frame < now.frame) {
            return {timing::late, {now.frame, now.epoch}};
        }
        return {timing::ok, {frame, now.epoch}};
    }

    struct handle {
        word          epoch;
        word          sequence;
        std::uint64_t first;
    };

    template <class Payload, word Frames, word Windows, word Groups, word Urgent>
    struct calendar {
        static_assert(Frames && Windows && Windows <= std::numeric_limits<word>::max() / Frames);
        static_assert(Groups && Windows <= std::numeric_limits<word>::max() / Groups);
        using timeline = grin::window<Payload, Groups, Urgent>;
        using plans    = std::array<typename timeline::plan, Windows>;
        struct request {
            // Either an arrival converted once under D69, or a date reevaluated at seal.
            deadline fixed;
            time_tag date;
            word     era;
            word     source;
            bool     urgent;
            Payload  value;
        };
        struct item {
            request event;
            word    serial;
        };
        struct counts {
            word late;
            word missed;
        };
        deadline                           start;
        std::array<item, Windows * Groups> pending;
        word                               used;
        word                               last;
        bool                               closed;

        timing submit(const request& event, handle& result) noexcept {
            if (closed) {
                return timing::sealed;
            }
            if (event.fixed.epoch != start.epoch) {
                return timing::stale;
            }
            if (used == pending.size() || last == std::numeric_limits<word>::max()) {
                return timing::full;
            }
            pending[used++] = {event, ++last};
            result          = {start.epoch, last, start.frame};
            return timing::ok;
        }
        timing edit(handle id, const request* replacement) noexcept {
            if (id.epoch != start.epoch || id.first != start.frame
                || (replacement && replacement->fixed.epoch != start.epoch)) {
                return timing::stale;
            }
            if (closed) {
                return timing::sealed;
            }
            for (word i = 0; i < used; ++i) {
                if (pending[i].serial != id.sequence) {
                    continue;
                }
                if (replacement) {
                    pending[i].event = *replacement;
                }
                else {
                    --used;
                    for (word j = i; j < used; ++j) {
                        pending[j] = pending[j + 1U];
                    }
                }
                return timing::ok;
            }
            return timing::stale;
        }
        // Output plans and counts remain untouched if even the final allocation fails.
        timing seal(const clock_sample& clock, arrival now, word tolerance, plans& out, counts& totals) noexcept {
            if (closed) {
                return timing::sealed;
            }
            if (now.epoch != start.epoch || now.frame > start.frame) {
                return timing::stale;
            }
            if (start.frame > std::numeric_limits<std::uint64_t>::max() - (Windows * Frames - 1U)) {
                return timing::range;
            }
            std::array<timeline, Windows> scratch{};
            for (word i = 0; i < Windows; ++i) {
                scratch[i].pending.start  = {start.frame + i * Frames, start.epoch};
                scratch[i].pending.frames = Frames;
            }
            counts delta{};
            for (word i = 0; i < used; ++i) {
                const auto& event = pending[i].event;
                auto        when  = event.date == grin::immediate ? conversion{timing::ok, event.fixed}
                                                                  : locate(clock, event.era, event.date, now, tolerance);
                if (when.code == timing::late || (when.due.frame < now.frame && when.code == timing::ok)) {
                    ++delta.late;
                    when.due = {start.frame, start.epoch};
                }
                else if (when.code != timing::ok) {
                    return when.code;
                }
                else if (when.due.frame < start.frame) {
                    ++delta.missed;
                    when.due = start;
                }
                const auto index = (when.due.frame - start.frame) / Frames;
                if (index >= Windows) {
                    return timing::range;
                }
                const auto result = scratch[index].commit(when.due, event.source, event.value, event.urgent);
                if (result != timing::ok) {
                    return result;
                }
            }
            plans next{};
            for (word i = 0; i < Windows; ++i) {
                const auto result = scratch[i].seal(next[i]);
                if (result != timing::ok) {
                    return result;
                }
            }
            closed = true;
            totals = delta;
            out    = next;
            return timing::ok;
        }
    };
} // namespace reference
#endif
